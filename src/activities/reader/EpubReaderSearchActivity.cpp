#include "EpubReaderSearchActivity.h"

#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include <FontCacheManager.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
namespace {
class SearchStream final : public Print {
 public:
  explicit SearchStream(epubSearch::Scanner& scanner) : scanner(scanner) {}
  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t* bytes, size_t count) override {
    if (!scanner.feed(reinterpret_cast<const char*>(bytes), count)) failed = true;
    processed += count;
    if (processed >= 32 * 1024) {
      processed = 0;
      vTaskDelay(1);
    }
    return count;
  }
  bool failed = false;

 private:
  epubSearch::Scanner& scanner;
  size_t processed = 0;
};
}  // namespace

EpubReaderSearchActivity::EpubReaderSearchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                     std::shared_ptr<Epub> epub)
    : UiListActivity("EpubReaderSearch", renderer, mappedInput), epub(std::move(epub)) {}

void EpubReaderSearchActivity::onEnter() {
  UiListActivity::onEnter();
  if (!epub) {
    cancel();
    return;
  }
  if (auto* cache = renderer.getFontCacheManager()) cache->clearCache();
  spineCount = epub->getSpineItemsCount();
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_BOOK_SEARCH), "",
                                                            epubSearch::MAX_QUERY, InputType::Text);
  if (!keyboard) {
    LOG_ERR("ESR", "OOM: search keyboard");
    cancel();
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    const auto* value = std::get_if<KeyboardResult>(&result.data);
    if (result.isCancelled || !value || !scanner.setQuery(value->text.c_str())) {
      cancel();
      return;
    }
    startScan(epubSearch::Direction::Forward, {});
  });
}

void EpubReaderSearchActivity::cancel() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void EpubReaderSearchActivity::startScan(const epubSearch::Direction newDirection, const epubSearch::Position anchor) {
  {
    RenderLock lock;
    closeRouting();
    app.clearTapFlash();
    direction = newDirection;
    results.reset(direction, anchor);
    failedSpines = 0;
    rowCount = 0;
    nav.reset();
    scanSpine = direction == epubSearch::Direction::Forward ? std::max(0, anchor.spine) : 0;
    scanEnd = direction == epubSearch::Direction::Forward ? spineCount : std::min(spineCount, anchor.spine + 1);
    phase = Phase::Scanning;
  }
  requestUpdate();
}

void EpubReaderSearchActivity::scanOneSpine() {
  const int spine = scanSpine.load();
  if (spine >= scanEnd || results.fullForward()) {
    publishResults();
    return;
  }

  const auto href = epub->getSpineItem(spine).href;
  bool ok = scanner.begin(spine);
  if (ok) {
    SearchStream stream(scanner);
    const bool read = epub->readItemContentsToStream(href, stream, 1024);
    const bool parsed = scanner.finish();
    ok = read && !stream.failed && parsed;
  }
  if (!ok) {
    ++failedSpines;
    LOG_ERR("ESR", "Search could not read spine %d", spine);
  }
  scanSpine = spine + 1;
  if (scanSpine >= scanEnd || results.fullForward()) publishResults();
  else if (spine % 8 == 7) requestUpdate();
}

void EpubReaderSearchActivity::publishResults() {
  // While scanning, the render task does not access the unpublished batch.
  int offset = 0;
  if (results.hasPrevious() && results.size()) {
    rowItems[offset] = {};
    rowItems[offset].label = tr(STR_BOOK_SEARCH_PREVIOUS);
    rowItems[offset].actionValue = offset;
    ++offset;
  }
  firstHitRow = offset;
  for (size_t i = 0; i < results.size(); ++i, ++offset) {
    const auto& hit = results.at(i);
    const int toc = epub->getTocIndexForSpineIndex(hit.start.spine);
    if (toc >= 0) {
      const auto chapter = epub->getTocItem(toc).title;
      std::snprintf(labels[offset].data(), labels[offset].size(), "%s", chapter.c_str());
      const int valid = utf8SafeTruncateBuffer(labels[offset].data(), std::strlen(labels[offset].data()));
      labels[offset][valid] = '\0';
    } else {
      std::snprintf(labels[offset].data(), labels[offset].size(), "%s %d", tr(STR_CHAPTER), hit.start.spine + 1);
    }
    rowItems[offset] = {};
    rowItems[offset].label = labels[offset].data();
    rowItems[offset].subtitle = hit.preview.data();
    rowItems[offset].actionValue = offset;
    rowItems[offset].bold = true;
  }
  if (results.hasNext() && results.size()) {
    rowItems[offset] = {};
    rowItems[offset].label = tr(STR_BOOK_SEARCH_NEXT);
    rowItems[offset].actionValue = offset;
    ++offset;
  }
  {
    RenderLock lock;
    closeRouting();
    rowCount = offset;
    nav.reset(firstHitRow);
    phase = Phase::Results;
  }
  requestUpdate();
}

bool EpubReaderSearchActivity::handleCustomInput() {
  if (phase.load() != Phase::Scanning) return false;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    cancel();
    return true;
  }
  scanOneSpine();
  return true;
}

int EpubReaderSearchActivity::listCount() const {
  return phase.load() == Phase::Results ? rowCount : 0;
}

const char* EpubReaderSearchActivity::headerTitle() const { return tr(STR_BOOK_SEARCH); }

void EpubReaderSearchActivity::activateIndex(const int index) {
  if (phase.load() != Phase::Results || index < 0 || index >= rowCount) return;
  if (index < firstHitRow) {
    startScan(epubSearch::Direction::Previous, results.at(0).start);
    return;
  }
  const int hitIndex = index - firstHitRow;
  if (hitIndex == static_cast<int>(results.size())) {
    startScan(epubSearch::Direction::Forward, results.at(results.size() - 1).start);
    return;
  }
  if (hitIndex >= static_cast<int>(results.size())) return;
  const auto& hit = results.at(hitIndex);
  app.clearTapFlash();
  setResult(BookSearchResult{hit.start.spine, hit.start.offset, hit.end});
  finish();
}

void EpubReaderSearchActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  if (phase.load() != Phase::Results) {
    screen.centeredText(tr(STR_BOOK_SEARCH_RUNNING), screen.theme().bodyText);
    return;
  }
  if (failedSpines) {
    auto style = screen.theme().smallText;
    style.align = fui::TextAlign::Center;
    const auto band = screen.takeTop(screen.target().lineHeight(style.font), screen.theme().spaceSm);
    screen.target().text(band, tr(STR_BOOK_SEARCH_PARTIAL), style);
  }
  if (!rowCount) {
    screen.centeredText(tr(STR_BOOK_SEARCH_EMPTY), screen.theme().bodyText);
    return;
  }
  fui::ListProps props;
  props.count = static_cast<uint16_t>(rowCount);
  props.items = rowItems.data();
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.subtitleText = screen.theme().smallText;
  props.subtitleText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
#endif
