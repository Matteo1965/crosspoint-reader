#pragma once
#include <algorithm>
#include <cmath>

namespace RoundedRaffHomeAlignment {
struct Span {
  int left;
  int right;
};
inline int expansionForScale(float scale) { return static_cast<int>(std::lround(12.0f / scale)); }
constexpr int minimumInset(int padding, int expansion) { return std::max(0, padding - expansion); }
constexpr Span expandedCover(int contentWidth, int coverWidth, int padding, int expansion) {
  const int tileWidth = std::max(0, contentWidth - 2 * padding);
  coverWidth = std::clamp(coverWidth, 0, tileWidth);
  const int x = padding + (tileWidth - coverWidth) / 2;
  return {std::max(0, x - expansion), std::min(contentWidth, x + coverWidth + expansion)};
}
}  // namespace RoundedRaffHomeAlignment
