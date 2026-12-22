#include "ClippingListLayout.h"

#include <cassert>
#include <cstdio>
#include <cstring>

namespace fui = freeink::ui;

class Target : public fui::DrawTarget {
 public:
  int16_t height = 27;
  fui::Size measureText(fui::FontId, const char* text, fui::TextStyle) const override {
    return {static_cast<int16_t>(strlen(text) * height / 2), height};
  }
  int16_t lineHeight(fui::FontId) const override { return height; }
  void fill(fui::Rect, fui::Paint, uint8_t, uint8_t) override {}
  void stroke(fui::Rect, fui::Paint, uint8_t, uint8_t, uint8_t) override {}
  void line(fui::Point, fui::Point, uint8_t, fui::Paint) override {}
  void triangle(fui::Point, fui::Point, fui::Point, fui::Paint) override {}
  void text(fui::Rect, const char*, fui::TextStyle) override {}
  void bitmap(fui::Rect, fui::BitmapRef, fui::BitmapMode, fui::Paint, fui::Rotation) override {}
};

void checkPages(int width, int height, int total, int lineHeight) {
  Target target;
  target.height = lineHeight;
  fui::DeviceContext device;
  device.width = width;
  device.height = height;
  device.hasTouch = true;
  device.minTouchSize = 44;
  auto theme = fui::themeTokensForLineHeight(lineHeight);
  theme.listRowRadius = 20;
  theme.listInset = 20;
  theme.listSidePadding = 20;
  theme.listRowGap = 6;
  int selected = 0;
  int seen = 0;
  int rows = 0;
  while (seen < total) {
    fui::InputSnapshot input;
    fui::InteractionBuffer<24> interactions;
    fui::Frame<24> frame(target, device, input, interactions);
    fui::Screen<24> screen(frame, theme);
    screen.setContentMarginFromScreen({107, 10, 12, 10});
    const auto footer = screen.takeBottom(std::max(theme.rowHeight, theme.minTouchSize), theme.spaceLg);
    fui::ListProps props;
    props.action = 1;
    props.inputMask = fui::InputTouch | fui::InputLongPress;
    props.labelText = theme.bodyText;
    props.labelText.maxLines = 1;
    props.labelText.bold = true;
    props.subtitleText = theme.smallText;
    props.subtitleText.maxLines = 1;
    props.scrollIndicator = false;
    props = screen.resolveListProps(props);
    fui::ListItem sample;
    sample.label = "17. - 15.";
    sample.subtitle = "A long note with words to wrap across the preview row of the reader.";
    const int compactHeight = fui::measureListRow(target, nullptr, screen.body().width, props, sample).height;
    rows = clippingListLayout::configureRows(props, target, screen.body());
    assert(props.subtitleText.maxLines == 1);
    if (compactHeight <= screen.body().height) {
      // The fixed page geometry is identical to the original single-preview-line row.
      assert(props.rowHeight == compactHeight);
    }
    const auto page = clippingListLayout::pageFor(selected, total, rows);
    assert(page.first == seen);
    fui::ListItem items[clippingListLayout::MAX_ROWS];
    for (int i = 0; i < page.count; ++i) {
      items[i].label = "17. - 15.";
      items[i].subtitle = "A long note with words to wrap across the preview row of the reader.";
      items[i].actionValue = page.first + i;
    }
    const int16_t third = footer.width / 3;
    fui::ButtonProps button;
    button.action = 3;
    button.label = "<";
    button.value = -1;
    button.enabled = page.number > 1;
    screen.button(button, {footer.x, footer.y, third, footer.height});
    button.label = ">";
    button.value = 1;
    button.enabled = page.number < page.total;
    screen.button(button, {static_cast<int16_t>(footer.x + 2 * third), footer.y, third, footer.height});
    const size_t controls = interactions.count();
    props.items = items;
    props.count = page.count;
    props.selectedIndex = selected - page.first;
    screen.list(props);
    assert(interactions.count() == controls + page.count && !interactions.overflowed());
    for (int i = 0; i < page.count; ++i) {
      const auto& hit = interactions.data()[controls + i];
      assert(hit.value == seen + i && hit.rect.bottom() <= footer.y);
      if (i) assert(interactions.data()[controls + i - 1].rect.bottom() <= hit.rect.y);
    }
    seen += page.count;
    const int next = clippingListLayout::pageSelection(selected, total, rows, 1);
    if (seen == total) assert(next == selected);
    else assert(next == seen);
    selected = next;
  }
  while (selected > 0) {
    const auto page = clippingListLayout::pageFor(selected, total, rows);
    selected = clippingListLayout::pageSelection(selected, total, rows, -1);
    assert(selected == page.first - rows);
  }
  assert(clippingListLayout::pageSelection(0, total, rows, -1) == 0);
  std::printf("%dx%d font=%d: all %d notes reachable, %d/page\n", width, height, lineHeight, total, rows);
}

int main() {
  for (int total : {1, 7, 8, 9, 17, 256, 1024}) {
    for (int lineHeight : {19, 29, 44, 60}) {
      checkPages(456, 811, total, lineHeight);
      checkPages(811, 456, total, lineHeight);
    }
  }
}
