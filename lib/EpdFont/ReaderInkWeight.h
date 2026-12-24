#pragma once

#include <cstdint>

namespace readerInkWeight {

enum class Level : uint8_t { Thinner, SlightlyThinner, Original, SlightlyThicker, Thicker, Count };
constexpr uint8_t kOriginalLevel = static_cast<uint8_t>(Level::Original);
constexpr uint8_t kLevelCount = static_cast<uint8_t>(Level::Count);

constexpr uint8_t normalize(uint8_t level) { return level < kLevelCount ? level : kOriginalLevel; }

// Shift coverage before quantizing. Fully white and black pixels remain
// unchanged; glyph dimensions, advances, kerning and cache sizes do not change.
constexpr uint8_t adjust(uint8_t alpha, uint8_t level) {
  if (alpha == 0 || alpha == 255) return alpha;
  const int shifted = static_cast<int>(alpha) + (static_cast<int>(normalize(level)) - kOriginalLevel) * 16;
  return static_cast<uint8_t>(shifted < 0 ? 0 : shifted > 255 ? 255 : shifted);
}

constexpr uint8_t quantize(uint8_t alpha, uint8_t level, bool twoBit) {
  const uint8_t a = adjust(alpha, level);
  return twoBit ? (a < 64 ? 0 : a < 128 ? 1 : a < 192 ? 2 : 3) : (a >= 128 ? 1 : 0);
}

}  // namespace readerInkWeight
