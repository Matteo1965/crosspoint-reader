#pragma once

#if HU_METALIO_MP3
#include <HalMemory.h>
#include <atomic>
#include <cstdint>
#include <string>

#include "Mp3Stream.h"

// Two joined workers per foreground playback session. The decoder owns the
// SD file; the feeder owns I2S and speaker-mode UART, the activity owns Bluetooth UART.
class MetalioMp3Player {
 public:
  enum class State { Idle, Starting, Playing, Finished, Failed };
  ~MetalioMp3Player();
  bool start(const std::string& path, uint32_t position = 0, bool startPaused = false, bool bluetooth = false);
  void stop();
  void togglePause();
  void setPaused(bool value);
  void changeVolume(int delta);
  void setVolume(uint8_t volume);
  uint32_t durationSeconds() const { return duration.load(); }

  State state() const { return status.load(); }
  bool isPaused() const { return paused.load(); }
  bool active() const { return state() == State::Starting || state() == State::Playing; }
  uint8_t volume() const { return level.load(); }
  uint32_t elapsedSeconds() const { return seconds.load(); }

 private:
  // Power-of-two size keeps the monotonic SPSC indexes valid across wrap.
  static constexpr uint32_t RING_FRAMES = 32768;
  static constexpr size_t CHUNK_FRAMES = 240;
  static constexpr uint32_t PREBUFFER_FRAMES = 28000;
  struct OutputBuffers {
    int16_t ring[RING_FRAMES * 2];
    int32_t wide[CHUNK_FRAMES * 2];
  };
  HalMemory::PsramBuffer decoderStorage;
  HalMemory::PsramBuffer outputStorage;
  Mp3Stream* decoder = nullptr;
  OutputBuffers* buffers = nullptr;
  // Only the activity task changes these, after both workers have joined.
  std::string filePath;
  Mp3Stream::Index index;
  uint32_t indexedModified = 0;
  uint32_t startSeconds = 0;
  bool bluetoothOutput = false;
  std::atomic<uint32_t> duration{0};
  std::atomic<State> status{State::Idle};
  std::atomic<bool> cancelled{false};
  std::atomic<bool> paused{false};
  std::atomic<bool> decodeDone{true};
  std::atomic<bool> feedDone{true};
  std::atomic<bool> decodeError{false};
  std::atomic<uint32_t> head{0}, tail{0};
  std::atomic<uint32_t> seconds{0};
  std::atomic<uint8_t> level{50};

  static void decoderTask(void* context);
  static void feederTask(void* context);
  bool decodeFile();
  State feed();
};
#endif
