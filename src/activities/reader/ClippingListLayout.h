#pragma once

#include <FreeInkApp.h>

#include <algorithm>

namespace clippingListLayout {
inline constexpr int MAX_ROWS = 8;

struct Page {
  int first;
  int count;
  int number;
  int total;
};

inline Page pageFor(const int selected, const int count, const int rows) {
  if (count <= 0) return {0, 0, 0, 0};
  const int page = std::clamp(selected, 0, count - 1) / rows;
  return {page * rows, std::min(rows, count - page * rows), page + 1, (count + rows - 1) / rows};
}

inline int pageSelection(const int selected, const int count, const int rows, const int direction) {
  if (count <= 0) return 0;
  const auto page = pageFor(selected, count, rows);
  const int next = std::clamp(page.number + direction, 1, page.total);
  return next == page.number ? selected : (next - 1) * rows;
}

inline int configureRows(freeink::ui::ListProps& props, const freeink::ui::DrawTarget& target,
                         const freeink::ui::Rect body) {
  const int baseHeight = props.rowHeight;
  const int labelHeight = target.lineHeight(props.labelText.font);
  const int subtitleHeight = target.lineHeight(props.subtitleText.font);
  const auto measure = [&] {
    return std::max(baseHeight, std::max(32, labelHeight * std::max<int>(1, props.labelText.maxLines) +
                                                subtitleHeight * std::max<int>(1, props.subtitleText.maxLines)) +
                                    2 * props.rowPaddingY);
  };
  props.rowHeight = measure();
  if (props.rowHeight > body.height) {
    props.subtitleText.maxLines = 1;
    props.rowPaddingY = 0;
    props.rowHeight = measure();
  }
  // Even an unusually short viewport should expose the first row as a touch target.
  props.partialTrailingRow = props.rowHeight > body.height;
  return std::clamp<int>(freeink::ui::listVisibleRows(body, props.rowHeight, props.rowGap), 1, MAX_ROWS);
}
}  // namespace clippingListLayout
