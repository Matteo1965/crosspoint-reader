#pragma once
#include <FreeInkApp.h>

#include <algorithm>
#include <cmath>

namespace Mp3PlayerLayout {
struct Controls {
  freeink::ui::Rect volume, media, progress, time, chapter;
};

template <size_t MaxInteractions>
Controls reserve(freeink::ui::Screen<MaxInteractions>& screen, int16_t line, int16_t timeLine, int16_t rowHeight,
                 int16_t gap, int16_t controlGap, int16_t progressGap) {
  screen.takeBottom(gap);
  return {screen.takeBottom(rowHeight, controlGap), screen.takeBottom(rowHeight, controlGap + progressGap),
          screen.takeBottom(12, gap), screen.takeBottom(timeLine, gap), screen.takeBottom(line, gap)};
}
inline int timerColumns(freeink::ui::Rect screen) { return screen.width > screen.height ? 2 : 1; }
inline int16_t timerRowHeight(int16_t available, int16_t preferred, int16_t gap, int count, int columns) {
  const int rows = (count + columns - 1) / columns;
  return rows ? std::max(0, std::min<int>(preferred, (available - (rows - 1) * gap) / rows)) : 0;
}
inline freeink::ui::Rect timerCell(freeink::ui::Rect row, int gap, int columns, int count, int index) {
  const int cell = (row.width - (columns - 1) * gap) / columns;
  const int column = index % columns;
  return {static_cast<int16_t>(row.x + column * (cell + gap)), row.y,
          static_cast<int16_t>(index == count - 1 && column == 0 ? row.width : cell), row.height};
}
inline int16_t chapterNavigationHeight(int16_t rowHeight) { return rowHeight + 2; }
inline int16_t chapterRowHeight(int16_t available, int16_t rowHeight, size_t pageSize) {
  return pageSize ? std::min<int>(rowHeight, available / int(pageSize)) : 0;
}
inline int16_t chapterArrowSize(int16_t height) { return std::max(1, std::min<int>(44, height - 4)); }

// A five-slot row shrinks by 5/4 of the requested edge movement: the first
// and last slot centers are one tenth of the row width in from its edges.
inline freeink::ui::Rect insetMedia(freeink::ui::Rect band, int edgeInset) {
  const int inset = std::clamp((edgeInset * 5 + 2) / 4, 0, std::max(0, (band.width - 5) / 2));
  band.x += inset;
  band.width -= 2 * inset;
  return band;
}

inline freeink::ui::Rect mediaSlot(freeink::ui::Rect band, int slot) {
  const int16_t x = band.x + band.width * slot / 5;
  const int16_t right = band.x + band.width * (slot + 1) / 5;
  return {x, band.y, static_cast<int16_t>(right - x), band.height};
}

// Match the renderer's physical bitmap fitting and native-size rounding.
inline freeink::ui::Rect bitmapFrame(int x, int y, int width, int height, int nativeW, int nativeH, bool snapNative) {
  if (snapNative && std::abs(width - nativeW) <= 1) width = nativeW;
  if (snapNative && std::abs(height - nativeH) <= 1) height = nativeH;
  const float ratio = std::min({1.0f, float(width) / nativeW, float(height) / nativeH});
  const int paintedW = static_cast<int>(std::floor((nativeW - 1) * ratio)) + 1;
  const int paintedH = static_cast<int>(std::floor((nativeH - 1) * ratio)) + 1;
  return {static_cast<int16_t>(x - 1), static_cast<int16_t>(y - 1),
          static_cast<int16_t>(paintedW + 2), static_cast<int16_t>(paintedH + 2)};
}

// Keep the chapter/status row immediately below the visible cover without moving the controls.
inline freeink::ui::Rect chapterForCover(freeink::ui::Rect chapter, const freeink::ui::Rect& cover, int16_t gap) {
  if (cover.width > 0 && cover.height > 0) {
    chapter.y = static_cast<int16_t>(std::min<int>(chapter.y, cover.bottom() + gap));
  }
  return chapter;
}
}  // namespace Mp3PlayerLayout
