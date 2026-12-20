#pragma once
#include <cstdint>

namespace MetalioVolumeKeys {
// Side UP/DOWN and bezel DOWN/UP are the physical increase/decrease pairs.
constexpr int releaseStep(uint8_t side, uint8_t bottom, uint8_t up, uint8_t down) {
  const bool increase = (side & up) || (bottom & down);
  const bool decrease = (side & down) || (bottom & up);
  return int(increase) - int(decrease);
}
}  // namespace MetalioVolumeKeys
