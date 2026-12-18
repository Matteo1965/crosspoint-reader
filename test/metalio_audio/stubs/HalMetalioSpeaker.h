#pragma once
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <thread>
namespace fake {
inline std::atomic<bool> chipOpen{false}, ampOn{false}, failChip{false}, silentClock{false};
inline std::atomic<size_t> frames{0};
}
class HalMetalioSpeaker {
 public:
  ~HalMetalioSpeaker() {
    fake::ampOn = false;
    fake::chipOpen = false;
  }
  bool begin(const std::atomic<bool>& cancelled) {
    if (cancelled || fake::failChip) return false;
    fake::chipOpen = true;
    return true;
  }
  bool amplifier(bool enabled) {
    fake::ampOn = enabled;
    return true;
  }
  size_t write(const int32_t*, size_t count) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    if (fake::silentClock) return 0;
    fake::frames += count;
    return count;
  }
};
