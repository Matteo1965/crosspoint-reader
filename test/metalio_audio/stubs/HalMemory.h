#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace fake {
inline std::atomic<int> allocations{0};
inline std::atomic<bool> failAllocation{false};
}
class HalMemory {
 public:
  struct HeapStats { size_t largestBlockBytes; };
  struct PsramDeleter {
    void operator()(uint8_t* p) const {
      if (p) --fake::allocations;
      delete[] p;
    }
  };
  using PsramBuffer = std::unique_ptr<uint8_t[], PsramDeleter>;
  static PsramBuffer allocatePsram(size_t bytes) {
    if (fake::failAllocation) return {};
    ++fake::allocations;
    return PsramBuffer(new uint8_t[bytes]);
  }
  static HeapStats getInternalHeap() { return {128 * 1024}; }
};
