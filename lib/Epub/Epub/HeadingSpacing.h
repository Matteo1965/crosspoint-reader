#pragma once

#include <cstdint>

namespace headingSpacing {
inline constexpr uint8_t kOptions[] = {0, 25, 50, 75, 100, 125, 150, 200};
inline constexpr uint8_t kDefaultPercent = 100;

constexpr uint8_t normalize(int percent) {
  for (const auto option : kOptions) {
    if (percent == option) return option;
  }
  return kDefaultPercent;
}

constexpr uint8_t normalizeBefore(int percent) {
  for (const auto option : kOptions) {
    if (percent == option) return option;
  }
  return 0;
}

constexpr int topGap(int lineHeight, bool embeddedStyle, uint8_t headingPercent) {
  return embeddedStyle ? 0 : (lineHeight * normalizeBefore(headingPercent) + 50) / 100;
}

// The unscaled body font's line advance, including configured line spacing.
constexpr int bottomGap(int lineHeight, bool heading, bool embeddedStyle, uint8_t headingPercent,
                        uint8_t paragraphPercent) {
  if (heading && !embeddedStyle) {
    return (lineHeight * normalize(headingPercent) + 50) / 100;
  }
  return paragraphPercent > 0 && paragraphPercent <= 100
             ? ((lineHeight / 2) * paragraphPercent + 50) / 100
             : 0;
}
}  // namespace headingSpacing
