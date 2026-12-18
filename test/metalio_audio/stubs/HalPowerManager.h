#pragma once
#include <atomic>
namespace fake { inline std::atomic<int> locks{0}; }
class HalPowerManager {
 public:
  struct Lock {
    Lock() { ++fake::locks; }
    ~Lock() { --fake::locks; }
  };
};
