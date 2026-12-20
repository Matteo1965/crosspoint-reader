#include "MetalioVolumeKeys.h"
#include "Mp3PlayerLayout.h"
#include "Mp3PlayerIcons.h"
#include "components/themes/roundedraff/RoundedRaffHomeAlignment.h"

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
  const auto controls = Mp3PlayerLayout::reserve(screen, 27, 20, 62, 4, 0, 7);
  assert(controls.volume.bottom() == body.bottom() - 4);
  assert(controls.media.bottom() == controls.volume.y);
  assert(controls.progress.bottom() == controls.media.y - 7);
  assert(controls.time.bottom() == controls.progress.y - 4);
  assert(controls.chapter.bottom() == controls.time.y - 4);
  assert(screen.body().bottom() == controls.chapter.y - 4);
  const int oldCover = body.height - 2 * (27 + 4) - (2 * 27 + 2 * 62 + 12 + 3 * 4 + 4 * 4 + 4) - 4;
  screen.takeTop(27, 4);
  screen.takeTop(27, 4);
  assert(screen.body().height - oldCover == 20);
  assert(screen.body().height == 396);  // ~594 panel pixels at 1.5x scale
  screen.takeTop(27, 4);
  assert(screen.body().bottom() == controls.chapter.y - 4);
  const fui::Rect shortCover{110, screen.body().y, 220, 180};
  const auto attached = Mp3PlayerLayout::chapterForCover(controls.chapter, shortCover, 4);
  assert(attached.y == shortCover.bottom() + 4);
  assert(attached.height == controls.chapter.height && attached.bottom() <= controls.time.y);
  const fui::Rect fullCover{screen.body().x, screen.body().y, screen.body().width, screen.body().height};
  assert(Mp3PlayerLayout::chapterForCover(controls.chapter, fullCover, 4).y == controls.chapter.y);
  assert(Mp3PlayerLayout::chapterForCover(controls.chapter, {}, 4).y == controls.chapter.y);

  const fui::Rect oldMedia{4, 600, 448, 62};
  const auto newMedia = Mp3PlayerLayout::insetMedia(oldMedia, 7);
  const auto firstOld = fui::centeredRect(Mp3PlayerLayout::mediaSlot(oldMedia, 0), fui::Size{32, 32});
  const auto firstNew = fui::centeredRect(Mp3PlayerLayout::mediaSlot(newMedia, 0), fui::Size{32, 32});
  const auto lastOld = fui::centeredRect(Mp3PlayerLayout::mediaSlot(oldMedia, 4), fui::Size{32, 32});
  const auto lastNew = fui::centeredRect(Mp3PlayerLayout::mediaSlot(newMedia, 4), fui::Size{32, 32});
  assert(std::abs(firstNew.x - firstOld.x - 7) <= 1);
  assert(std::abs(lastOld.right() - lastNew.right() - 7) <= 1);
  assert(newMedia.y == oldMedia.y && newMedia.height == oldMedia.height);
  for (int i = 0; i < 4; ++i) {
    assert(Mp3PlayerLayout::mediaSlot(newMedia, i).right() == Mp3PlayerLayout::mediaSlot(newMedia, i + 1).x);
  }
  const fui::Rect shiftedCover{shortCover.x, static_cast<int16_t>(shortCover.y + 7),
                               shortCover.width, shortCover.height};
  assert(Mp3PlayerLayout::chapterForCover(controls.chapter, shiftedCover, 4).y == attached.y + 7);
  const auto nativeFrame = Mp3PlayerLayout::bitmapFrame(66, 277, 551, 552, 552, 552, true);
  assert(nativeFrame.x == 65 && nativeFrame.y == 276 && nativeFrame.width == 554 && nativeFrame.height == 554);
  const auto scaledFrame = Mp3PlayerLayout::bitmapFrame(66, 277, 400, 400, 552, 552, true);
  assert(scaledFrame.width == 402 && scaledFrame.height == 402);
  const auto nonSquareFrame = Mp3PlayerLayout::bitmapFrame(60, 200, 300, 400, 400, 700, true);
  assert(nonSquareFrame.width == 231 && nonSquareFrame.height == 402);
  using namespace RoundedRaffHomeAlignment;
  assert(expansionForScale(1.5f) == 8);
  constexpr auto oldSpan = expandedCover(456, 310, 20, 0);
  constexpr auto newSpan = expandedCover(456, 310, 20, 8);
  static_assert(newSpan.left == oldSpan.left - 8 && newSpan.right == oldSpan.right + 8);
  constexpr auto fullSpan = expandedCover(456, 416, 20, 8);
  static_assert(fullSpan.left == minimumInset(20, 8) && fullSpan.right == 456 - minimumInset(20, 8));
  constexpr auto oddSpan = expandedCover(456, 311, 20, 8);
  static_assert(oddSpan.right - oddSpan.left == 327);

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
