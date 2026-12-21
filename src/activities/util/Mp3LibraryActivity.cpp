#if HU_METALIO_MP3
#include "Mp3LibraryActivity.h"

#include <Bitmap.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <utility>

#include "Mp3LibraryLayout.h"
#include "Mp3PlayerActivity.h"
#include "Mp3PlayerIcons.h"
#include "components/CatalogScreens.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId SELECT = 1;
constexpr int PREVIOUS = -1;
constexpr int NEXT = -2;
constexpr int RESUME = -3;
constexpr int BROWSE = -4;
constexpr int THUMB = 240;
static_assert(Mp3PlaybackStore::BOOK_PAGE_SIZE == Mp3LibraryLayout::PAGE_SIZE);
}  // namespace

Mp3LibraryActivity::Mp3LibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Mp3Library", renderer, mappedInput),
      UiAppHost(renderer),
      artwork{Mp3Artwork("/.crosspoint/audio/.library-0.bmp", THUMB, THUMB),
              Mp3Artwork("/.crosspoint/audio/.library-1.bmp", THUMB, THUMB),
              Mp3Artwork("/.crosspoint/audio/.library-2.bmp", THUMB, THUMB),
              Mp3Artwork("/.crosspoint/audio/.library-3.bmp", THUMB, THUMB),
              Mp3Artwork("/.crosspoint/audio/.library-4.bmp", THUMB, THUMB),
              Mp3Artwork("/.crosspoint/audio/.library-5.bmp", THUMB, THUMB)} {}

void Mp3LibraryActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
    resetUi();
    app.on(SELECT, &Mp3LibraryActivity::selectEvent, this);
    app.on(Mp3LibraryLayout::RESUME_ACTION, &Mp3LibraryActivity::footerEvent, this);
    app.on(Mp3LibraryLayout::BROWSE_ACTION, &Mp3LibraryActivity::footerEvent, this);
    app.setScreen(&Mp3LibraryActivity::screenEntry, this);
    last = Mp3PlaybackStore::loadLastTrack();
  }
  loadPage("", Mp3PlaybackStore::PageDirection::FromAnchor);
}

void Mp3LibraryActivity::onExit() {
  closeRouting();
  for (auto& art : artwork) art.clear();
  Activity::onExit();
}

void Mp3LibraryActivity::loadPage(const std::string& anchor, Mp3PlaybackStore::PageDirection direction) {
  auto next = Mp3PlaybackStore::bookPage(anchor, direction);
  if (!anchor.empty() && next.count == 0) return;
  {
    RenderLock lock;
    closeRouting();
    mappedInput.discardBufferedTouch();
    for (auto& art : artwork) art.clear();
    page = std::move(next);
    loaded = 0;
    notice = Notice::None;
  }
  requestUpdate();
}

void Mp3LibraryActivity::showNotice(Notice value) {
  {
    RenderLock lock;
    notice = value;
  }
  requestUpdate();
}

void Mp3LibraryActivity::resumeLast() {
  auto record = Mp3PlaybackStore::loadLastTrack();
  if (record.path.empty()) {
    // Keep an existing Resume target retryable after a failed SD read.
    showNotice(Notice::NoResume);
    return;
  }
  {
    RenderLock lock;
    last = record;
    notice = Notice::None;
  }
  openPlayer(std::move(record));
}

void Mp3LibraryActivity::openPlayer(Mp3PlaybackStore::LastTrack record) {
  if (record.path.empty()) {
    showNotice(Notice::NoResume);
    return;
  }
  auto activity = makeUniqueNoThrow<Mp3PlayerActivity>(renderer, mappedInput, std::move(record.path), true,
                                                      record.bluetooth);
  if (!activity) {
    LOG_ERR("MP3", "Cannot allocate player screen");
    showNotice(Notice::MemoryError);
    return;
  }
  closeRouting();
  startActivityForResult(std::move(activity), [this](const ActivityResult&) {
    RenderLock lock;
    closeRouting();
    last = Mp3PlaybackStore::loadLastTrack();
    notice = Notice::None;
    ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  });
}

void Mp3LibraryActivity::action(int value) {
  using Mp3PlaybackStore::PageDirection;
  if (value == PREVIOUS && page.hasPrevious && page.count) {
    loadPage(page.books[0].folder, PageDirection::Before);
  } else if (value == NEXT && page.hasNext && page.count) {
    loadPage(page.books[page.count - 1].folder, PageDirection::After);
  } else if (value == RESUME) {
    resumeLast();
  } else if (value == BROWSE) {
    activityManager.goToFileBrowser(Mp3PlaybackStore::LIBRARY_ROOT);
  } else if (value >= 0 && static_cast<size_t>(value) < page.count) {
    const auto& book = page.books[value];
    auto record = Mp3PlaybackStore::loadBookLastTrack(book.folder);
    if (record.path.empty()) record = {book.firstTrack, false, last.bluetooth};
    openPlayer(std::move(record));
  }
}

void Mp3LibraryActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    finish();
    return;
  }
  const auto route = routeTouch(mappedInput);
  if (route.routed && app.invalidated()) requestUpdate();
  if (route) return;
  if (mappedInput.wasReleased(Button::NavPrevious)) {
    action(PREVIOUS);
    return;
  }
  if (mappedInput.wasReleased(Button::NavNext)) {
    action(NEXT);
    return;
  }
  if (ignoreConfirmRelease) {
    if (!mappedInput.isPressed(Button::Confirm)) ignoreConfirmRelease = false;
  } else if (mappedInput.wasReleased(Button::Confirm) && !last.path.empty()) {
    action(RESUME);
    return;
  }

  // Decode one bounded thumbnail per loop, never on the render task.
  if (loaded < page.count) {
    {
      RenderLock lock;
      artwork[loaded].load(page.books[loaded].firstTrack);
      ++loaded;
    }
    if (loaded == page.count) requestUpdate();
  }
}

void Mp3LibraryActivity::screenEntry(UiScreen& screen, void* context) {
  static_cast<Mp3LibraryActivity*>(context)->buildScreen(screen);
}

void Mp3LibraryActivity::footerEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3LibraryActivity*>(context);
  self->app.clearTapFlash();
  if (event.action == Mp3LibraryLayout::RESUME_ACTION) {
    self->action(RESUME);
  } else if (event.action == Mp3LibraryLayout::BROWSE_ACTION) {
    self->action(BROWSE);
  }
}

void Mp3LibraryActivity::selectEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3LibraryActivity*>(context);
  self->app.clearTapFlash();
  self->action(event.value);
}

void Mp3LibraryActivity::drawBook(UiScreen& screen, fui::Rect rect, size_t index) {
  const auto& theme = screen.theme();
  const auto& book = page.books[index];
  const auto& art = artwork[index];
  const bool ready = index < loaded;
  const auto& tags = art.tags();
  const int16_t gap = theme.spaceSm;
  auto title = theme.smallText;
  title.align = fui::TextAlign::Center;
  title.bold = true;
  title.maxLines = 1;
  auto artist = title;
  artist.bold = false;
  const int16_t line = screen.target().lineHeight(title.font);
  const int16_t coverHeight = std::max<int>(0, rect.height - 2 * line - gap);
  const fui::Rect cover{rect.x, rect.y, rect.width, coverHeight};
  bool drawn = false;
  if (ready && art.hasCover() && coverHeight > 0) {
    HalFile file;
    if (Storage.openFileForRead("MP3", art.cachePath(), file)) {
      Bitmap bitmap(file);
      if (bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.is1Bit()) {
        const int width = renderer.bitmapWidth(bitmap), height = renderer.bitmapHeight(bitmap);
        if (width > 0 && height > 0) {
          const float ratio = std::min({1.0f, float(cover.width) / width, float(cover.height) / height});
          const auto image = fui::centeredRect(cover, fui::Size{static_cast<int16_t>(std::max(1, int(width * ratio))),
                                                               static_cast<int16_t>(std::max(1, int(height * ratio)))});
          drawn = renderer.drawBitmap(bitmap, image.x, image.y, image.width, image.height);
          if (drawn) renderer.drawRect(image.x, image.y, image.width, image.height);
        }
      }
    }
  }
  if (!drawn && cover.height > 0) {
    const int16_t iconSize = std::min<int>(48, std::min(cover.width, cover.height));
    screen.target().bitmap(fui::centeredRect(cover, fui::Size{iconSize, iconSize}), Mp3PlayerIcons::Play,
                           fui::BitmapMode::Contain, fui::Paint::solid(fui::Color::Black));
  }
  const auto slash = book.folder.find_last_of('/');
  const char* heading = ready && tags.album[0] ? tags.album.data() : book.folder.c_str() + slash + 1;
  if (book.folder == Mp3PlaybackStore::LIBRARY_ROOT && !(ready && tags.album[0])) heading = tr(STR_MP3_HOME_AUDIO);
  screen.target().text(fui::Rect{rect.x, static_cast<int16_t>(cover.bottom() + gap), rect.width, line}, heading, title);
  if (ready && tags.artist[0])
    screen.target().text(fui::Rect{rect.x, static_cast<int16_t>(cover.bottom() + gap + line), rect.width, line},
                         tags.artist.data(), artist);
  screen.frame().hit(rect, SELECT, static_cast<int16_t>(index));
}

void Mp3LibraryActivity::buildScreen(UiScreen& screen) {
  catalogScreenHeader(screen, renderer, tr(STR_MP3_PLAYER));
  const auto& theme = screen.theme();
  const int16_t gap = theme.spaceSm;
  screen.insetContent(fui::Insets{0, gap, gap, gap});
  const int16_t controlHeight = std::max<int>(theme.minTouchSize, screen.target().lineHeight(theme.bodyText.font) + 8);

  // The text-only footer belongs to the whole library, never the card above it.
  const auto controls = Mp3LibraryLayout::reserveFooter(screen, controlHeight);
  Mp3LibraryLayout::footerButtons(screen, controls, tr(STR_BROWSE_FILES), tr(STR_MP3_RESUME), !last.path.empty());
  const int16_t ruleY = controls.y - Mp3LibraryLayout::FOOTER_NAV_GAP / 2;
  screen.target().line({controls.x, ruleY}, {static_cast<int16_t>(controls.right() - 1), ruleY}, 1,
                       fui::Paint::solid(fui::Color::Black));

  if (notice != Notice::None) {
    auto message = theme.smallText;
    message.align = fui::TextAlign::Center;
    auto band = screen.takeTop(screen.target().lineHeight(message.font), gap);
    screen.target().text(band, notice == Notice::MemoryError ? tr(STR_MEMORY_ERROR) : tr(STR_MP3_NO_RESUME), message);
  }

  if (!page.count) {
    catalogCenteredBlock(screen, {{tr(STR_NO_FILES_FOUND)}});
    return;
  }
  const auto navigation = screen.takeBottom(controlHeight, 0);
  fui::ButtonProps button;
  button.action = SELECT;
  button.icon = Mp3PlayerIcons::PagePrevious;
  button.iconSize = std::min<int>(36, controlHeight - 4);
  button.value = PREVIOUS;
  button.enabled = page.hasPrevious;
  screen.button(button, Mp3LibraryLayout::column(navigation, 0, 3));
  button.icon = Mp3PlayerIcons::PageNext;
  button.value = NEXT;
  button.enabled = page.hasNext;
  screen.button(button, Mp3LibraryLayout::column(navigation, 2, 3));
  char pageNumber[32];
  snprintf(pageNumber, sizeof(pageNumber), "%zu / %zu", page.firstIndex / Mp3PlaybackStore::BOOK_PAGE_SIZE + 1,
           (page.total + Mp3PlaybackStore::BOOK_PAGE_SIZE - 1) / Mp3PlaybackStore::BOOK_PAGE_SIZE);
  auto pageStyle = theme.smallText;
  pageStyle.align = fui::TextAlign::Center;
  screen.target().text(Mp3LibraryLayout::column(navigation, 1, 3), pageNumber, pageStyle);

  const auto body = screen.body();
  for (size_t i = 0; i < page.count; ++i) {
    drawBook(screen, Mp3LibraryLayout::cell(body, i, gap), i);
  }
}

void Mp3LibraryActivity::render(RenderLock&&) {
  renderer.clearScreen();
  renderUi();
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), last.path.empty() ? "" : tr(STR_MP3_RESUME), "<", ">");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
#if CROSSPOINT_GRAY_UI
  if (renderer.displayNativeGrayFrame()) return;
#endif
  renderer.displayBuffer();
}
#endif
