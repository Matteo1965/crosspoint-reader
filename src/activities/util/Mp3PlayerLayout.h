#pragma once
#include <FreeInkApp.h>

#include <algorithm>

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
// Keep the chapter/status row immediately below the visible cover without moving the controls.
inline freeink::ui::Rect chapterForCover(freeink::ui::Rect chapter, const freeink::ui::Rect& cover, int16_t gap) {
  if (cover.width > 0 && cover.height > 0) {
    chapter.y = static_cast<int16_t>(std::min<int>(chapter.y, cover.bottom() + gap));
  }
  return chapter;
}
}  // namespace Mp3PlayerLayout
