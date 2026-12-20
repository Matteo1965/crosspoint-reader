#include "MetalioMp3Player.h"
#include "Mp3Stream.h"

#include <HalMemory.h>
#include <HalMetalioSpeaker.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cassert>
#include <cstdio>

namespace {
template <typename Predicate>
void waitFor(Predicate predicate) {
  for (int i = 0; i < 3000 && !predicate(); ++i) vTaskDelay(1);
  assert(predicate());
}

void checkReleased(MetalioMp3Player& player) {
  player.stop();
  waitFor([] { return fake::tasks == 0; });
  assert(fake::allocations == 0 && fake::openFiles == 0 && fake::locks == 0);
  assert(!fake::ampOn && !fake::chipOpen);
}
size_t expectedFrames(const std::string& path) {
  HalFile file;
  assert(Storage.openFileForRead("MP3", path, file));
  auto stream = std::make_unique<Mp3Stream>();
  const auto read = [](void* ctx, uint8_t* dst, size_t count) { return static_cast<HalFile*>(ctx)->read(dst, count); };
  const auto seek = [](void* ctx, uint64_t position) { return static_cast<HalFile*>(ctx)->seek64(position); };
  assert(stream->begin(&file, read, seek, file.fileSize64()));
  size_t frames = 0;
  for (;;) {
    const auto block = stream->next();
    assert(block.result != Mp3Stream::Result::Error);
    if (block.result == Mp3Stream::Result::End) return frames;
    frames += block.frames;
  }
}
}  // namespace

int main(int argc, char** argv) {
  assert(argc == 3);
  const std::string path(argv[1]);
  const size_t expected = expectedFrames(path);
  MetalioMp3Player player;
  using State = MetalioMp3Player::State;
  assert(player.start(path));
  waitFor([&] { return player.state() == State::Playing; });
  player.togglePause();
  assert(player.isPaused());
  waitFor([] { return !fake::ampOn; });
  const auto pausedAt = fake::frames.load();
  vTaskDelay(30);
  assert(fake::frames == pausedAt);
  player.changeVolume(200);
  assert(player.volume() == 100);
  player.changeVolume(-200);
  assert(player.volume() == 0);
  player.togglePause();
  waitFor([&] { return player.state() == State::Finished; });
  assert(player.elapsedSeconds() >= 2);
  assert(fake::frames == expected + 240);  // all input frames plus silent DMA priming
  checkReleased(player);

  assert(player.start(path));
  waitFor([&] { return player.state() == State::Playing; });
  player.togglePause();
  checkReleased(player);

  const std::string absent = "/not-a-real-mp3-file";
  assert(player.start(absent));
  waitFor([&] { return player.state() == State::Failed; });
  checkReleased(player);

  const std::string longTrack(argv[2]);
  assert(player.start(longTrack, 30, true));
  waitFor([&] { return player.state() == State::Playing; });
  assert(player.durationSeconds() >= 75 && player.durationSeconds() <= 76);
  assert(player.isPaused() && player.elapsedSeconds() == 30 && !fake::ampOn);
  assert(player.start(longTrack, 60, true));
  waitFor([&] { return player.state() == State::Playing; });
  assert(player.isPaused() && player.elapsedSeconds() == 60);
  assert(player.start(longTrack, 74));
  waitFor([&] { return player.state() == State::Finished; });
  assert(player.elapsedSeconds() == player.durationSeconds());
  checkReleased(player);
  assert(player.start(path));
  checkReleased(player);
  assert(player.start(longTrack));
  checkReleased(player); // cancel startup/scan on a different file
  player.setVolume(35);
  assert(player.volume() == 35);

  fake::peak = 0;
  assert(player.start(path));
  waitFor([&] { return player.state() == State::Finished; });
  const auto speakerPeak = fake::peak.load();
  checkReleased(player);
  constexpr uint32_t speakerGain = 35 * 35 * 65536 / 10000;
  assert(speakerPeak > 0 && speakerPeak % speakerGain == 0);
  fake::peak = 0;
  assert(player.start(path, 0, false, true));
  waitFor([&] { return player.state() == State::Finished; });
  constexpr uint32_t bluetoothGain = 80 * 80 * 65536 / 10000;
  assert(fake::peak == speakerPeak / speakerGain * bluetoothGain && player.volume() == 35);
  checkReleased(player);
  fake::peak = 0;
  assert(player.start(path));
  waitFor([&] { return player.state() == State::Finished; });
  assert(fake::peak == speakerPeak && player.volume() == 35);
  checkReleased(player);

  // Bluetooth output never energizes the local amplifier. The real UART
  // ownership/mode sequence is separately tested with the HAL mock.
  assert(player.start(longTrack, 30, true, true));
  waitFor([&] { return player.state() == State::Playing; });
  assert(fake::btOutput && !fake::ampOn && player.isPaused());
  const auto framesBeforeBluetoothResume = fake::frames.load();
  player.setPaused(true);
  player.setPaused(true);
  assert(player.isPaused());
  player.setPaused(false);
  player.setPaused(false);
  waitFor([&] { return fake::frames.load() > framesBeforeBluetoothResume && !player.isPaused(); });
  assert(!fake::ampOn);
  assert(player.start(longTrack, 60, true, true));
  waitFor([&] { return player.state() == State::Playing; });
  assert(fake::btOutput && !fake::ampOn && player.elapsedSeconds() == 60);
  checkReleased(player);

  fake::failChip = true;
  assert(player.start(path));
  waitFor([&] { return player.state() == State::Failed; });
  checkReleased(player);
  fake::failChip = false;

  fake::silentClock = true;
  assert(player.start(path));
  waitFor([&] { return player.state() == State::Failed; });
  checkReleased(player);
  fake::silentClock = false;

  for (int core : {0, 1}) {
    fake::failCore = core;
    assert(!player.start(path));
    assert(player.state() == State::Failed);
    checkReleased(player);
  }
  fake::failCore = -1;
  fake::failAllocation = true;
  assert(!player.start(path));
  checkReleased(player);
  std::puts("MP3 session: pause, resume, EOF, stop, missing file, chip/clock, task and allocation failures PASS");
}
