#if HU_METALIO_MP3
#include "MetalioMp3Player.h"

#include <HalMetalioSpeaker.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <optional>

#include "Mp3Stream.h"

MetalioMp3Player::~MetalioMp3Player() { stop(); }

bool MetalioMp3Player::start(const std::string& path) {
  stop();
  filePath = &path;
  cancelled = paused = decodeError = false;
  head = tail = seconds = 0;
  // minimp3 has a large decode scratch frame on the stack. The decoder
  // accesses SD, so its stack is internal RAM, not external PSRAM.
  const auto internal = HalMemory::getInternalHeap();
  if (internal.largestBlockBytes < 24 * 1024) {
    LOG_ERR("MP3", "Insufficient contiguous internal RAM for decoder stack");
    status = State::Failed;
    return false;
  }
  decoderStorage = HalMemory::allocatePsram(sizeof(Mp3Stream));
  outputStorage = HalMemory::allocatePsram(sizeof(OutputBuffers));
  if (!decoderStorage || !outputStorage) {
    LOG_ERR("MP3", "PSRAM allocation failed");
    stop();
    status = State::Failed;
    return false;
  }
  decoder = std::construct_at(reinterpret_cast<Mp3Stream*>(decoderStorage.get()));
  buffers = std::construct_at(reinterpret_cast<OutputBuffers*>(outputStorage.get()));
  status = State::Starting;
  decodeDone = false;
  if (xTaskCreatePinnedToCore(decoderTask, "mp3_decode", 24 * 1024, this, 3, nullptr, 0) != pdPASS) {
    LOG_ERR("MP3", "Cannot start decoder task");
    decodeDone = true;
    stop();
    status = State::Failed;
    return false;
  }
  feedDone = false;
  // The panel's producer tasks run at top priority on both cores. A
  // same-priority blocking DMA feeder and PSRAM ring cover those refreshes.
  if (xTaskCreatePinnedToCore(feederTask, "mp3_feed", 6144, this, configMAX_PRIORITIES - 1, nullptr, 1) != pdPASS) {
    LOG_ERR("MP3", "Cannot start speaker task");
    feedDone = true;
    stop();
    status = State::Failed;
    return false;
  }
  return true;
}

void MetalioMp3Player::stop() {
  cancelled = true;
  // The workers close the SD handle and I2S before publishing completion.
  // Never delete a task while it is holding the storage/I2C mutex.
  while (!decodeDone || !feedDone) vTaskDelay(pdMS_TO_TICKS(10));
  if (decoder) std::destroy_at(decoder);
  if (buffers) std::destroy_at(buffers);
  decoder = nullptr;
  buffers = nullptr;
  decoderStorage.reset();
  outputStorage.reset();
  filePath = nullptr;
  status = State::Idle;
}

void MetalioMp3Player::togglePause() {
  if (state() == State::Playing) paused = !paused.load();
}

void MetalioMp3Player::changeVolume(int delta) {
  level = static_cast<uint8_t>(std::clamp(static_cast<int>(level.load()) + delta, 0, 100));
}

void MetalioMp3Player::decoderTask(void* context) {
  auto* self = static_cast<MetalioMp3Player*>(context);
  const bool ok = self->decodeFile();
  if (!ok) LOG_ERR("MP3", "MP3 stream could not be decoded");
  if (uxTaskGetStackHighWaterMark(nullptr) < 1024) LOG_ERR("MP3", "Decoder stack margin below 1 KiB");
  self->decodeError = !ok;
  self->decodeDone = true;  // no further access to self
  vTaskDelete(nullptr);
}

bool MetalioMp3Player::decodeFile() {
  HalFile file;
  if (!Storage.openFileForRead("MP3", *filePath, file)) return false;
  const auto read = [](void* ctx, uint8_t* dst, size_t count) {
    return static_cast<HalFile*>(ctx)->read(dst, count);
  };
  const auto seek = [](void* ctx, uint64_t position) { return static_cast<HalFile*>(ctx)->seek64(position); };
  if (!decoder->begin(&file, read, seek, file.fileSize64())) return false;
  while (!cancelled) {
    const auto block = decoder->next();
    switch (block.result) {
      case Mp3Stream::Result::End:
        return true;
      case Mp3Stream::Result::Error:
        return false;
      case Mp3Stream::Result::More:
        vTaskDelay(1);
        continue;
      case Mp3Stream::Result::Frames:
        break;
    }
    size_t sent = 0;
    while (!cancelled && sent < block.frames) {
      const uint32_t h = head.load();
      const uint32_t index = h & (RING_FRAMES - 1);
      const size_t freeFrames = RING_FRAMES - (h - tail.load());
      const size_t n = std::min({block.frames - sent, freeFrames, static_cast<size_t>(RING_FRAMES - index)});
      if (n == 0) {
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
      std::memcpy(buffers->ring + index * 2, block.stereo + sent * 2, n * 2 * sizeof(int16_t));
      head.store(h + static_cast<uint32_t>(n));  // publishes the copied samples
      sent += n;
    }
    vTaskDelay(1);
  }
  return true;
}

void MetalioMp3Player::feederTask(void* context) {
  auto* self = static_cast<MetalioMp3Player*>(context);
  const State endState = self->feed();
  self->cancelled = true;  // also unblocks a producer when the sink fails
  self->status = endState;
  self->feedDone = true;  // no further access to self
  vTaskDelete(nullptr);
}

MetalioMp3Player::State MetalioMp3Player::feed() {
  std::optional<HalPowerManager::Lock> powerLock(std::in_place);
  // Do not open the speaker until the first refill has succeeded.
  while (!cancelled && !decodeDone && head.load() - tail.load() < PREBUFFER_FRAMES) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  if (cancelled) return State::Idle;
  if (decodeError || head.load() == tail.load()) return State::Failed;
  HalMetalioSpeaker speaker;
  if (!speaker.begin(cancelled)) return cancelled ? State::Idle : State::Failed;
  // Send a quiet frame before enabling the amplifier.
  std::memset(buffers->wide, 0, sizeof(buffers->wide));
  if (speaker.write(buffers->wide, CHUNK_FRAMES) != CHUNK_FRAMES || !speaker.amplifier(true)) return State::Failed;
  bool amp = true;
  status = State::Playing;
  uint64_t played = 0;
  unsigned stalled = 0;
  while (!cancelled) {
    if (paused) {
      if (amp) {
        // Let the already submitted DMA samples finish before muting.
        vTaskDelay(pdMS_TO_TICKS(80));
        if (cancelled) return State::Idle;
        if (!paused) continue;
        if (!speaker.amplifier(false)) return State::Failed;
        amp = false;
        powerLock.reset();
      }
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    if (!amp) {
      powerLock.emplace();
      if (!speaker.amplifier(true)) return State::Failed;
      amp = true;
    }
    const uint32_t t = tail.load();
    const uint32_t index = t & (RING_FRAMES - 1);
    const size_t n = std::min({CHUNK_FRAMES, static_cast<size_t>(head.load() - t),
                               static_cast<size_t>(RING_FRAMES - index)});
    if (n == 0) {
      if (decodeDone) {
        // The producer may have published its final block between our
        // head snapshot and its completion flag. Do not lose that block.
        if (head.load() != t) continue;
        // The DMA holds up to 60 ms of samples after the final write.
        vTaskDelay(pdMS_TO_TICKS(80));
        return decodeError ? State::Failed : State::Finished;
      }
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    const int32_t v = level.load();
    const int32_t gain = v * v * 65536 / 10000;
    for (size_t i = 0; i < n * 2; ++i) {
      buffers->wide[i] = static_cast<int32_t>(buffers->ring[index * 2 + i]) * gain;
    }
    const size_t written = speaker.write(buffers->wide, n);
    if (written == 0) {
      if (++stalled >= 3) {
        LOG_ERR("MP3", "Speaker clock timeout");
        return State::Failed;
      }
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    stalled = 0;
    tail.store(t + static_cast<uint32_t>(written));
    played += written;
    seconds.store(static_cast<uint32_t>(played / Mp3Stream::OUTPUT_RATE));
  }
  return State::Idle;
}
#endif
