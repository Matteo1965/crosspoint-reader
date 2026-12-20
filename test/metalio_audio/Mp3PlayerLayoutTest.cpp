#include "MetalioVolumeKeys.h"
#include "Mp3PlayerLayout.h"
#include "Mp3PlayerIcons.h"

#include <cassert>
#include <bit>

namespace fui = freeink::ui;

class Target : public fui::DrawTarget {
 public:
  fui::Size measureText(fui::FontId, const char*, fui::TextStyle) const override { return {100, 27}; }
  int16_t lineHeight(fui::FontId) const override { return 27; }
  void fill(fui::Rect, fui::Paint, uint8_t, uint8_t) override {}
  void stroke(fui::Rect, fui::Paint, uint8_t, uint8_t, uint8_t) override {}
  void line(fui::Point, fui::Point, uint8_t, fui::Paint) override {}
  void triangle(fui::Point, fui::Point, fui::Point, fui::Paint) override {}
  void text(fui::Rect, const char*, fui::TextStyle) override {}
  void bitmap(fui::Rect, fui::BitmapRef, fui::BitmapMode, fui::Paint, fui::Rotation) override {}
};

int main() {
  using namespace Mp3PlayerIcons;
  static_assert(sizeof(BluetoothBits) == 180 && sizeof(BluetoothOffBits) == 180);
  static_assert(sizeof(BluetoothGray4) == 1458 && sizeof(BluetoothOffGray4) == 1458);
  unsigned levels = 0, offLevels = 0;
  for (const uint8_t packed : BluetoothGray4) {
    levels |= 1u << (packed >> 4);
    levels |= 1u << (packed & 15);
  }
  for (const uint8_t packed : BluetoothOffGray4) {
    offLevels |= 1u << (packed >> 4);
    offLevels |= 1u << (packed & 15);
  }
  assert((levels & 0x8001) == 0x8001 && std::popcount(levels) >= 8 && offLevels == 0x1ff);
  for (int ink = 0; ink <= 15; ++ink) {
    assert(15 * ((ink * 256 + 14) / 15) / 256 == ink);
  }

  Target target;
  fui::DeviceContext device;
  device.width = 456;
  device.height = 811;
  fui::InputSnapshot input;
  fui::InteractionBuffer<8> interactions;
  fui::Frame<8> frame(target, device, input, interactions);
  fui::ThemeTokens theme{};
  fui::Screen<8> screen(frame, theme);
  screen.setContentMargin({107, 4, 40, 4});
  const auto body = screen.body();
  const auto controls = Mp3PlayerLayout::reserve(screen, 27, 20, 62, 4, 0);
  assert(controls.volume.bottom() == body.bottom() - 4);
  assert(controls.media.bottom() == controls.volume.y);
  assert(controls.progress.bottom() == controls.media.y);
  assert(controls.time.bottom() == controls.progress.y - 4);
  assert(controls.chapter.bottom() == controls.time.y - 4);
  assert(screen.body().bottom() == controls.chapter.y - 4);
  const int oldCover = body.height - 2 * (27 + 4) - (2 * 27 + 2 * 62 + 12 + 3 * 4 + 4 * 4 + 4) - 4;
  screen.takeTop(27, 4);
  screen.takeTop(27, 4);
  assert(screen.body().height - oldCover == 27);
  screen.takeTop(27, 4);
  assert(screen.body().bottom() == controls.chapter.y - 4);

  constexpr uint8_t up = 1u << 3, down = 1u << 4;
  using MetalioVolumeKeys::releaseStep;
  static_assert(releaseStep(up, 0, up, down) == 1);
  static_assert(releaseStep(down, 0, up, down) == -1);
  static_assert(releaseStep(0, up, up, down) == -1);
  static_assert(releaseStep(0, down, up, down) == 1);
  static_assert(releaseStep(up, up, up, down) == 0);
  static_assert(releaseStep(up, down, up, down) == 1);
  static_assert(releaseStep(0, 0, up, down) == 0);
}
