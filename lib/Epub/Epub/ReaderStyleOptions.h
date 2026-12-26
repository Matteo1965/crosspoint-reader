#pragma once

#include <cstdint>

namespace readerStyle {
enum Mode : uint8_t { Off = 0, Full = 1, Partial = 2 };
inline constexpr uint8_t kHeadingSizes[] = {100, 110, 120, 133, 150, 175, 200, 0};

constexpr uint8_t normalizeHeadingSize(int percent) {
  for (const auto option : kHeadingSizes) {
    if (percent == option) return option;
  }
  return 0;
}
}  // namespace readerStyle
