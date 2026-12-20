#pragma once
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <thread>
namespace fake {
inline std::atomic<bool> chipOpen{false}, ampOn{false}, failChip{false}, silentClock{false};
inline std::atomic<size_t> frames{0};
inline std::atomic<uint32_t> peak{0};
inline std::atomic<bool> btOutput{false};
}
class HalMetalioSpeaker {
 public:
  ~HalMetalioSpeaker() {
    fake::ampOn = false;
    fake::chipOpen = false;
    fake::btOutput = false;
  }
  bool begin(const std::atomic<bool>& cancelled, bool bluetooth = false) {
    if (cancelled || fake::failChip) return false;
    fake::chipOpen = true;
    fake::btOutput = bluetooth;
    return true;
  }
  bool amplifier(bool enabled) {
    fake::ampOn = enabled && !fake::btOutput;
    return true;
  }
  size_t write(const int32_t* samples, size_t count) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    if (fake::silentClock) return 0;
    auto peak = fake::peak.load();
    for (size_t i = 0; i < count * 2; ++i) {
      const uint32_t magnitude = static_cast<uint32_t>(samples[i] < 0 ? -int64_t{samples[i]} : samples[i]);
      if (magnitude > peak) peak = magnitude;
    }
    fake::peak = peak;
    fake::frames += count;
    return count;
  }
};
