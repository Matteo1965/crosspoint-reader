#pragma once

#if HU_METALIO_MP3
#include <atomic>
#include <cstddef>
#include <cstdint>

// Exclusive, task-local speaker owner for the S31 Plus. The board helper
// owns the shared expander; never change the radio rail from this class.
class HalMetalioSpeaker {
 public:
  HalMetalioSpeaker() = default;
  ~HalMetalioSpeaker();
  HalMetalioSpeaker(const HalMetalioSpeaker&) = delete;
  HalMetalioSpeaker& operator=(const HalMetalioSpeaker&) = delete;

  bool begin(const std::atomic<bool>& cancelled, bool bluetooth = false);
  // Caller already owns the open UART; mode 1 is also the Bluetooth exit path.
  static bool selectSpeakerMode(const std::atomic<bool>& cancelled);
  bool amplifier(bool enabled);
  size_t write(const int32_t* stereo, size_t frames);
  void end();

 private:
  void* tx = nullptr;
  bool uartOpen = false;
  bool bluetoothOutput = false;
  bool channelEnabled = false;
};
#endif
