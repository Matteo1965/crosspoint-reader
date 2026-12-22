#include "MetalioVolumeKeys.h"
#include "Mp3LibraryLayout.h"
#include "Mp3PlayerLayout.h"
#include "Mp3PlayerIcons.h"
#include "Mp3SleepTimer.h"
#include "components/themes/roundedraff/RoundedRaffHomeAlignment.h"

#include <cassert>
#include <bit>
#include <cstdio>

namespace fui = freeink::ui;

class Target : public fui::DrawTarget {
 public:
  int16_t height = 27;
  fui::Size measureText(fui::FontId, const char*, fui::TextStyle) const override { return {100, height}; }
  int16_t lineHeight(fui::FontId) const override { return height; }
  void fill(fui::Rect, fui::Paint, uint8_t, uint8_t) override {}
  void stroke(fui::Rect, fui::Paint, uint8_t, uint8_t, uint8_t) override {}
  void line(fui::Point, fui::Point, uint8_t, fui::Paint) override {}
  void triangle(fui::Point, fui::Point, fui::Point, fui::Paint) override {}
  void text(fui::Rect, const char*, fui::TextStyle) override {}
  void bitmap(fui::Rect, fui::BitmapRef, fui::BitmapMode, fui::Paint, fui::Rotation) override {}
};

void checkChapterPage(int width, int height, fui::Insets safe, int rows) {
  Target target;
  target.height = 29;
  fui::DeviceContext device;
  device.width = width;
  device.height = height;
  device.hasTouch = true;
  device.minTouchSize = 44;
  device.safeArea = safe;
  fui::InputSnapshot input;
  fui::InteractionBuffer<24> interactions;
  fui::Frame<24> frame(target, device, input, interactions);
  // RoundedRaff theme metrics + UI_12 physical advanceY=43, /1.5 -> 29.
  auto theme = fui::themeTokensForLineHeight(29);
  theme.headerHeight = 84;
  theme.listRowRadius = 20;
  theme.listInset = 20;
  theme.listSidePadding = 20;
  theme.listRowGap = 6;
  theme.bodyText.bold = true;
  fui::Screen<24> screen(frame, theme);
  // CatalogScreens.cpp: topPadding=13, headerHeight=84, verticalSpacing=10.
  // UITheme::getMetrics sets buttonHintsHeight=0 on touch devices.
  screen.setContentMarginFromScreen({107, 0, 0, 0});
  screen.insetContent(fui::Insets{theme.spaceSm, theme.spaceSm, 0, theme.spaceSm});
  auto navigation = screen.takeBottom(Mp3PlayerLayout::chapterNavigationHeight(theme.rowHeight), theme.spaceSm);
  const int16_t half = (navigation.width - theme.spaceSm) / 2;
  fui::ButtonProps button;
  button.action = 6;
  button.icon = Mp3PlayerIcons::PagePrevious;
  button.iconSize = Mp3PlayerLayout::chapterArrowSize(navigation.height);
  button.value = -2;
  screen.button(button, fui::Rect{navigation.x, navigation.y, half, navigation.height});
  button.icon = Mp3PlayerIcons::PageNext;
  button.value = -3;
  screen.button(button, fui::Rect{static_cast<int16_t>(navigation.x + half + theme.spaceSm), navigation.y, half,
                                 navigation.height});
  fui::ListProps list;
  list.count = rows;
  list.action = 6;
  list.selectedIndex = 0;
  list.inputMask = fui::InputDefault;
  list.rowHeight = Mp3PlayerLayout::chapterRowHeight(screen.body().height, theme.rowHeight, rows);
  list.rowGap = 0;
  list.rowPaddingY = 0;
  list.scrollIndicator = false;
  list.rowProvider = [](void*, uint16_t index, fui::ListItem& item) {
    item.label = "Track.mp3";
    item.value = index == 0 ? "00:20:30" : nullptr;
    item.actionValue = index;
  };
  const auto body = screen.body();
  screen.list(list, body.height);
  std::printf("screen=%dx%d, available=%d, default row=%d, actual row=%d, rendered rows=%zu/%d, interactions=%zu\n",
              width, height, body.height, theme.rowHeight, list.rowHeight, interactions.count() - 2, rows,
              interactions.count());
  assert(interactions.count() == size_t(rows + 2) && !interactions.overflowed());
  assert(navigation.height == 68 && button.iconSize == 44);
  for (int i = 0; i < rows; ++i) {
    const auto& hit = interactions.data()[2 + i];
    assert(hit.value == i);
    assert(hit.rect.height >= 44 && hit.rect.bottom() <= navigation.y);
    if (i) assert(interactions.data()[1 + i].rect.bottom() <= hit.rect.y);
  }
}

void checkLibraryPage(int width, int height, int columns) {
  Target target;
  target.height = 29;
  fui::DeviceContext device;
  device.width = width;
  device.height = height;
  device.hasTouch = true;
  device.minTouchSize = 44;
  device.safeArea = {1, 1, 8, 1};
  fui::InputSnapshot input;
  fui::InteractionBuffer<24> interactions;
  fui::Frame<24> frame(target, device, input, interactions);
  auto theme = fui::themeTokensForLineHeight(29);
  fui::Screen<24> screen(frame, theme);
  screen.setContentMarginFromScreen({107, 0, 0, 0});
  const auto gap = theme.spaceSm;
  screen.insetContent({0, gap, gap, gap});
  const int control = std::max<int>(theme.minTouchSize, target.height + 8);
  const auto footer = Mp3LibraryLayout::reserveFooter(screen, control);
  const auto navigation = screen.takeBottom(control, 0);
  const auto resume = Mp3LibraryLayout::column(footer, Mp3LibraryLayout::RESUME_COLUMN, 2);
  const auto browse = Mp3LibraryLayout::column(footer, Mp3LibraryLayout::BROWSE_COLUMN, 2);
  const auto prev = Mp3LibraryLayout::column(navigation, 0, 3);
  const auto counter = Mp3LibraryLayout::column(navigation, 1, 3);
  const auto next = Mp3LibraryLayout::column(navigation, 2, 3);
  assert(browse.right() == resume.x && resume.right() == footer.right());
  assert(prev.right() == counter.x && counter.right() == next.x && next.right() == navigation.right());
  assert(footer.y - navigation.bottom() == Mp3LibraryLayout::FOOTER_NAV_GAP);
  Mp3LibraryLayout::footerButtons(screen, footer, "Browse", "Resume", true);
  assert(frame.hit(prev, 1, -1) && frame.hit(next, 1, -2));
  const auto body = screen.body();
  for (int i = 0; i < 6; ++i) {
    const auto rect = Mp3LibraryLayout::cell(body, i, gap);
    assert(rect.width >= 44 && rect.height - 2 * target.height - gap > 0);
    assert(rect.y >= body.y && rect.bottom() <= navigation.y && rect.right() <= body.right());
    if (i % columns) assert(Mp3LibraryLayout::cell(body, i-1, gap).right() <= rect.x);
    if (i >= columns) assert(Mp3LibraryLayout::cell(body, i-columns, gap).bottom() <= rect.y);
    assert(frame.hit(rect, 1, i));
  }
  assert(interactions.count() == 10 && !interactions.overflowed());
  std::printf("Audio library %dx%d: 6 visible non-overlapping cards\n", width, height);
}

void checkLibraryFooterRouting(int width, int height) {
  Target target;
  target.height = 29;
  fui::DeviceContext device;
  device.width = width;
  device.height = height;
  device.hasTouch = true;
  device.minTouchSize = 44;
  device.safeArea = {1, 1, 8, 1};
  struct State {
    fui::Rect footer{}, navigation{};
    bool canResume = true;
    int resume = 0, browse = 0, nav = 0;
  } state;
  fui::FreeInkApp<24, 6> app(target, device);
  app.on(Mp3LibraryLayout::RESUME_ACTION, [](const fui::ActionEvent&, void* ctx) {
    ++static_cast<State*>(ctx)->resume;
  }, &state);
  app.on(Mp3LibraryLayout::BROWSE_ACTION, [](const fui::ActionEvent&, void* ctx) {
    ++static_cast<State*>(ctx)->browse;
  }, &state);
  app.on(1, [](const fui::ActionEvent&, void* ctx) { ++static_cast<State*>(ctx)->nav; }, &state);
  app.setScreen([](fui::Screen<24>& screen, void* ctx) {
    auto& s = *static_cast<State*>(ctx);
    screen.setContentMarginFromScreen({107, 0, 0, 0});
    const auto gap = screen.theme().spaceSm;
    screen.insetContent({0, gap, gap, gap});
    s.footer = Mp3LibraryLayout::reserveFooter(screen, screen.theme().minTouchSize);
    Mp3LibraryLayout::footerButtons(screen, s.footer, "Browse", "Resume", s.canResume);
    s.navigation = screen.takeBottom(screen.theme().minTouchSize);
    fui::ButtonProps button;
    button.action = 1;
    button.icon = Mp3PlayerIcons::PagePrevious;
    screen.button(button, Mp3LibraryLayout::column(s.navigation, 0, 3));
    button.icon = Mp3PlayerIcons::PageNext;
    screen.button(button, Mp3LibraryLayout::column(s.navigation, 2, 3));
  }, &state);
  app.render();
  auto tap = [&](int column, int y) {
    const auto rect = Mp3LibraryLayout::column(state.footer, column, 2);
    fui::InputSnapshot released;
    released.touchReleased = true;
    released.touchX = rect.x + rect.width / 2;
    released.touchY = y;
    return app.route(released);
  };
  const int center = state.footer.y + state.footer.height / 2;
  assert(tap(Mp3LibraryLayout::RESUME_COLUMN, center).action == Mp3LibraryLayout::RESUME_ACTION);
  assert(state.resume == 1 && state.browse == 0);
  assert(tap(Mp3LibraryLayout::BROWSE_COLUMN, center).action == Mp3LibraryLayout::BROWSE_ACTION);
  assert(state.resume == 1 && state.browse == 1);
  assert(tap(Mp3LibraryLayout::RESUME_COLUMN, state.footer.bottom() + 1).action == Mp3LibraryLayout::RESUME_ACTION);
  assert(state.resume == 2);
  assert(tap(Mp3LibraryLayout::RESUME_COLUMN, state.footer.y).action == Mp3LibraryLayout::RESUME_ACTION);
  assert(tap(Mp3LibraryLayout::RESUME_COLUMN, state.footer.bottom() + Mp3LibraryLayout::FOOTER_LIFT - 1).action ==
         Mp3LibraryLayout::RESUME_ACTION);
  assert(state.resume == 4);
  for (int col = 0; col < 2; ++col) {
    assert(!tap(col, state.navigation.bottom() + Mp3LibraryLayout::FOOTER_NAV_GAP / 2));
    assert(tap(col, state.navigation.y + state.navigation.height / 2).action == 1);
  }
  assert(state.nav == 2 && state.resume == 4 && state.browse == 1);
  state.canResume = false;
  app.render();
  assert(!tap(Mp3LibraryLayout::RESUME_COLUMN, center) && state.resume == 4);
  assert(tap(Mp3LibraryLayout::BROWSE_COLUMN, center) && state.browse == 2);
}

void checkTimerMenu(int width, int height) {
  Target target;
  target.height = 29;
  fui::DeviceContext device;
  device.width = width;
  device.height = height;
  device.hasTouch = true;
  device.minTouchSize = 44;
  device.safeArea = {1, 1, 8, 1};
  fui::InputSnapshot input;
  fui::InteractionBuffer<24> interactions;
  fui::Frame<24> frame(target, device, input, interactions);
  auto theme = fui::themeTokensForLineHeight(29);
  fui::Screen<24> screen(frame, theme);
  fui::HeaderProps header;
  header.title = "Audio";
  header.trailingIcon = Mp3PlayerIcons::Bluetooth;
  header.trailingAction = 4;
  header.trailingSize = 48;
  header.trailingAdjacentIcon = Mp3PlayerIcons::SleepTimerOff;
  header.trailingAdjacentAction = 5;
  header.trailingAdjacentValue = Mp3SleepTimer::Open;
  fui::header(frame, fui::Rect{0, 0, static_cast<int16_t>(width), 84}, header);
  assert(interactions.count() == 2);
  assert(interactions.data()[1].rect.right() <= interactions.data()[0].rect.x);
  for (int i = 0; i < 2; ++i) {
    auto rect = interactions.data()[i].rect;
    input.touchReleased = true;
    input.touchX = rect.x + rect.width / 2;
    input.touchY = rect.y + rect.height / 2;
    auto event = interactions.route(input);
    assert(event.action == (i ? 5 : 4));
    if (i) assert(event.value == Mp3SleepTimer::Open);
  }
  interactions.clear();
  screen.setContentMarginFromScreen({107, 0, 40, 0});
  const int16_t gap = theme.spaceSm;
  screen.insetContent({gap, gap, gap, gap});
  const int firstRowY = screen.body().y;
  const int count = sizeof(Mp3SleepTimer::Options) / sizeof(Mp3SleepTimer::Options[0]);
  const int columns = Mp3PlayerLayout::timerColumns(frame.screen());
  const int16_t rowHeight = Mp3PlayerLayout::timerRowHeight(screen.body().height, theme.rowHeight, gap, count, columns);
  assert(rowHeight >= theme.minTouchSize);
  for (int i = 0; i < count; i += columns) {
    const auto row = screen.takeTop(rowHeight, gap);
    for (int j = 0; j < columns && i + j < count; ++j) {
      auto rect = Mp3PlayerLayout::timerCell(row, gap, columns, count, i + j);
      fui::ButtonProps button;
      button.action = 5;
      button.value = Mp3SleepTimer::Options[i+j];
      button.label = "Timer";
      screen.button(button, rect);
    }
  }
  assert(interactions.count() == 7 && !interactions.overflowed());
  assert(interactions.data()[0].rect.y == firstRowY);
  for (int i = 0; i < count; ++i) {
    auto rect = interactions.data()[i].rect;
    assert(rect.y >= 107 && rect.bottom() <= height - 40);
    for (int j = 0; j < i; ++j) {
      auto other = interactions.data()[j].rect;
      assert(rect.right() <= other.x || other.right() <= rect.x ||
             rect.bottom() <= other.y || other.bottom() <= rect.y);
    }
    input.touchX = rect.x + rect.width / 2;
    input.touchY = rect.y + rect.height / 2;
    const auto event = interactions.route(input);
    assert(event.action == 5 && event.value == Mp3SleepTimer::Options[i]);
  }
  std::printf("Sleep timer menu %dx%d: all seven options and header buttons route separately\n", width, height);
}

void checkSleepTimer() {
  using namespace Mp3SleepTimer;
  Timer timer;
  assert(!timer.active() && !timer.expires(100, true) && !timer.defersIdleSleep(true));
  assert(!timer.set(13, 0) && !timer.active());
  const uint32_t start = UINT32_MAX - 1000;
  assert(timer.set(15, start) && timer.active());
  assert(timer.defersIdleSleep(false) && timer.defersIdleSleep(true));
  assert(timer.remainingMinutes(start) == 15);
  assert(!timer.expires(start + 899999u, true));
  assert(timer.remainingMinutes(start + 899999u) == 1);
  assert(timer.expires(start + 900000u, false));
  assert(timer.remainingMinutes(start + 900000u) == 0);
  assert(timer.set(ChapterEnd, 0));
  assert(!timer.defersIdleSleep(false) && timer.defersIdleSleep(true));
  assert(!timer.expires(0xffffffffu, false) && timer.expires(100, true));
  timer.clear();
  assert(!timer.active() && !timer.expires(100, true));
  assert(timer.set(30, 0) && timer.set(60, 1000));
  assert(!timer.expires(1800000, false) && timer.expires(3601000, false));
  assert(timer.set(Off, 0) && !timer.active());
  std::puts("Audio sleep timer: off, duration, chapter end, reset and millis rollover PASS");
}

int main() {
  checkSleepTimer();
  checkTimerMenu(456, 811);
  checkTimerMenu(811, 456);
  checkLibraryFooterRouting(456, 811);
  checkLibraryFooterRouting(811, 456);
  checkLibraryPage(456, 811, 2);
  checkLibraryPage(811, 456, 3);
  checkChapterPage(456, 811, {1, 1, 8, 1}, 10);
  checkChapterPage(456, 811, {8, 1, 1, 1}, 10);
  checkChapterPage(811, 456, {1, 1, 1, 8}, 5);
  checkChapterPage(811, 456, {1, 8, 1, 1}, 5);

  using namespace Mp3PlayerIcons;
  for (int y = 0; y < 32; ++y) {
    for (int x = 0; x < 32; ++x) {
      const bool left = PagePreviousBits[y * 4 + x / 8] & (0x80 >> (x % 8));
      const int mirror = 31 - x;
      const bool right = PageNextBits[y * 4 + mirror / 8] & (0x80 >> (mirror % 8));
      assert(left == right);
    }
  }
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
  assert(expansionForScale(1.5f) == 35);
  constexpr auto old078 = expandedCover(456, 310, 20, 8);
  constexpr auto new079 = expandedCover(456, 310, 20, 35);
  static_assert(new079.left == old078.left - 27 && new079.right == old078.right + 27);
  static_assert(expandedCover(456, 416, 20, 35).left == 0);
  static_assert(expandedCover(456, 416, 20, 35).right == 456);
  // Typical tall cover regains its original 720 physical rows without touching the progress bar.
  constexpr auto nativeTall = placeCover(315, 480, 416, 8, 494, 4);
  static_assert(nativeTall.width == 315 && nativeTall.height == 480 && nativeTall.top == 8);
  constexpr auto nativeExtraTall = placeCover(315, 490, 416, 8, 494, 4);
  static_assert(nativeExtraTall.width == 315 && nativeExtraTall.height == 490 && nativeExtraTall.top == 0);
  constexpr auto nativeNormal = placeCover(310, 466, 416, 8, 494, 4);
  static_assert(nativeNormal.top == 8 && nativeNormal.width == 310 && nativeNormal.height == 466);
  constexpr auto tooTall = placeCover(315, 600, 416, 8, 494, 4);
  static_assert(tooTall.top == 0 && tooTall.height == 490 && tooTall.width == 257);
  constexpr auto tooWide = placeCover(600, 400, 416, 8, 494, 4);
  static_assert(tooWide.top == 8 && tooWide.width == 416 && tooWide.height == 277);
  constexpr auto tall = fitCover(315, 480, 416, 466);
  static_assert(tall.width == 305 && tall.height == 466);
  constexpr auto wide = fitCover(600, 400, 416, 466);
  static_assert(wide.width == 416 && wide.height == 277);
  static_assert(fitCover(310, 466, 416, 466).width == 310);
  static_assert(fitCover(310, 466, 416, 466).height == 466);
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
