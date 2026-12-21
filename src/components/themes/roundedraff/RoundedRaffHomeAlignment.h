#pragma once
#include <algorithm>
#include <cmath>

namespace RoundedRaffHomeAlignment {
struct Span {
  int left;
  int right;
};
inline int expansionForScale(float scale) { return static_cast<int>(std::lround(52.0f / scale)); }
constexpr int minimumInset(int padding, int expansion) { return std::max(0, padding - expansion); }
constexpr Span expandedCover(int contentWidth, int coverWidth, int padding, int expansion) {
  const int tileWidth = std::max(0, contentWidth - 2 * padding);
  coverWidth = std::clamp(coverWidth, 0, tileWidth);
  const int x = padding + (tileWidth - coverWidth) / 2;
  return {std::max(0, x - expansion), std::min(contentWidth, x + coverWidth + expansion)};
}
struct CoverSize {
  int width;
  int height;
};
// Preserve aspect ratio; leave already-fitting thumbnails at native size.
constexpr CoverSize fitCover(int width, int height, int maxWidth, int maxHeight) {
  if (width <= 0 || height <= 0 || maxWidth <= 0 || maxHeight <= 0) return {0, 0};
  if (width <= maxWidth && height <= maxHeight) return {width, height};
  if (static_cast<long long>(width) * maxHeight > static_cast<long long>(height) * maxWidth) {
    return {maxWidth, std::max(1, static_cast<int>(static_cast<long long>(height) * maxWidth / width))};
  }
  return {std::max(1, static_cast<int>(static_cast<long long>(width) * maxHeight / height)), maxHeight};
}
// Use the original thumbnail dimensions whenever it fits between the header
// and progress bar. Borrow the existing vertical padding before resampling.
struct CoverPlacement {
  int top;
  int width;
  int height;
};
constexpr CoverPlacement placeCover(int width, int height, int maxWidth, int preferredTop, int progressTop,
                                    int minGap) {
  const auto size = fitCover(width, height, maxWidth, progressTop - minGap);
  return {std::max(0, std::min(preferredTop, progressTop - minGap - size.height)), size.width, size.height};
}
}  // namespace RoundedRaffHomeAlignment
