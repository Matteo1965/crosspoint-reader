#pragma once

#include <FreeInkUI.h>

namespace Mp3LibraryLayout {
inline constexpr int PAGE_SIZE = 6;
inline freeink::ui::Rect cell(freeink::ui::Rect body, int index, int gap) {
  const int columns = body.width > body.height ? 3 : 2;
  const int rows = PAGE_SIZE / columns;
  const int width = (body.width - (columns - 1) * gap) / columns;
  const int height = (body.height - (rows - 1) * gap) / rows;
  return {static_cast<int16_t>(body.x + (index % columns) * (width + gap)),
          static_cast<int16_t>(body.y + (index / columns) * (height + gap)),
          static_cast<int16_t>(width), static_cast<int16_t>(height)};
}
}
