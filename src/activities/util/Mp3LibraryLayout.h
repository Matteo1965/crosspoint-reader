#pragma once

#include <FreeInkUI.h>

namespace Mp3LibraryLayout {
inline constexpr int PAGE_SIZE = 6;
inline constexpr int BROWSE_COLUMN = 0;
inline constexpr int RESUME_COLUMN = 1;
inline freeink::ui::Rect column(freeink::ui::Rect band, int index, int columns) {
  const int left = band.x + band.width * index / columns;
  const int right = band.x + band.width * (index + 1) / columns;
  return {static_cast<int16_t>(left), band.y, static_cast<int16_t>(right - left), band.height};
}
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
