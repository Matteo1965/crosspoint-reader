#pragma once
#include <FreeInkApp.h>

namespace Mp3PlayerLayout {
struct Controls {
  freeink::ui::Rect volume, media, progress, time, chapter;
};

template <size_t MaxInteractions>
Controls reserve(freeink::ui::Screen<MaxInteractions>& screen, int16_t line, int16_t timeLine, int16_t rowHeight,
                 int16_t gap, int16_t controlGap) {
  screen.takeBottom(gap);
  return {screen.takeBottom(rowHeight, controlGap), screen.takeBottom(rowHeight, controlGap),
          screen.takeBottom(12, gap), screen.takeBottom(timeLine, gap), screen.takeBottom(line, gap)};
}
}  // namespace Mp3PlayerLayout
