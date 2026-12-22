#include "EpubReaderClippingListActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "ClippingStore.h"
#include "DictionaryDefinitionActivity.h"
#include "MappedInputManager.h"
#include "clippings/ClippingPreview.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {

constexpr int ENTER_DELETE_MODE_MS = 700;

}  // namespace

EpubReaderClippingListActivity::EpubReaderClippingListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("EpubReaderClippings", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void EpubReaderClippingListActivity::onEnter() {
  UiListActivity::onEnter();
  pageRows.store(1);
  app.on(ACTION_PAGE, &EpubReaderClippingListActivity::pageAction, this);
  initialListRender = true;
  rebuildRows();
}

int EpubReaderClippingListActivity::listCount() const { return static_cast<int>(CLIPPINGS.clippingCount()); }

const char* EpubReaderClippingListActivity::headerTitle() const { return tr(STR_CLIPPINGS); }

void EpubReaderClippingListActivity::rebuildRows() {
  windowStart = -1;
  windowCount = 0;
}

void EpubReaderClippingListActivity::refreshRowWindow(const int start, const int count) {
  const int total = listCount();
  const int clamped = std::clamp(start, 0, std::max(0, total - 1));
  const int rows = std::min({ROW_WINDOW, total - clamped, count});
  if (clamped == windowStart && rows == windowCount) return;

  windowCount = rows;
  for (int slot = 0; slot < windowCount; ++slot) {
    const size_t clippingIndex = static_cast<size_t>(clamped + slot);
    const Clipping* clipping = CLIPPINGS.clippingAt(clippingIndex);
    previewLengths[slot] = 0;
    previews[slot][0] = '\0';
    if (!clipping || !CLIPPINGS.readClippingPreview(clippingIndex, previews[slot].data(), previews[slot].size(),
                                                    previewLengths[slot])) {
      LOG_ERR("CLIP", "Failed to read clipping %u", static_cast<unsigned>(clippingIndex));
    }

    fui::ListItem item;
    const char* chapter = clipping && clipping->chapterTitle[0] != '\0' ? clipping->chapterTitle : tr(STR_CLIPPINGS);
    snprintf(labels[slot].data(), labels[slot].size(), "%02u. - %s", static_cast<unsigned>(clippingIndex + 1), chapter);
    item.label = labels[slot].data();
    item.bold = true;
    item.subtitle = previews[slot].data();
    item.icon = listIconFor(UIIcon::Bookmark, 32);
    item.actionValue = static_cast<int16_t>(clippingIndex);
    rowItems[slot] = item;
  }
  windowStart = clamped;
}

void EpubReaderClippingListActivity::openSelected() {
  if (confirmPopup.isActive() || nav.selected < 0 || nav.selected >= listCount()) return;
  const Clipping* clipping = CLIPPINGS.clippingAt(static_cast<size_t>(nav.selected));
  if (!clipping) return;
  static constexpr StrId OPTIONS[] = {StrId::STR_OPEN, StrId::STR_GO_TO_PASSAGE};
  const bool anchored = clipping->startOffset != UINT32_MAX && clipping->endOffset != UINT32_MAX;
  confirmPopup.show(StrId::STR_CLIPPINGS, OPTIONS, anchored ? 2 : 1, 0, [this](const int index) {
    if (index == 0) {
      readSelected();
      return;
    }
    const Clipping* selectedClipping = CLIPPINGS.clippingAt(static_cast<size_t>(nav.selected));
    if (!selectedClipping) return;
    ProgressChangeResult result;
    result.spineIndex = selectedClipping->spineIndex;
    result.page = selectedClipping->startPage;
    result.hasVisibleTextOffset = true;
    result.visibleTextOffset = selectedClipping->startOffset;
    setResult(std::move(result));
    finish();
  });
  requestUpdate();
}

void EpubReaderClippingListActivity::readSelected() {
  if (nav.selected < 0 || nav.selected >= listCount()) return;
  const Clipping* clipping = CLIPPINGS.clippingAt(static_cast<size_t>(nav.selected));
  std::string text;
  if (!clipping || !CLIPPINGS.readClippingText(static_cast<size_t>(nav.selected), text)) return;
  const std::string title = clipping->chapterTitle[0] != '\0' ? clipping->chapterTitle : tr(STR_CLIPPINGS);
  auto detail = makeUniqueNoThrow<DictionaryDefinitionActivity>(renderer, mappedInput, title, std::move(text));
  if (!detail) {
    LOG_ERR("CLIP", "Failed to allocate clipping detail activity");
    return;
  }
  startActivityForResult(std::move(detail), [this](const ActivityResult&) { requestUpdate(); });
}

void EpubReaderClippingListActivity::activateIndex(const int index) {
  if (confirmPopup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  openSelected();
}

void EpubReaderClippingListActivity::onRowLongPress(const int index) {
  if (confirmPopup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  showDeleteConfirmation();
}

void EpubReaderClippingListActivity::showDeleteConfirmation() {
  if (listCount() == 0 || confirmPopup.isActive()) return;
  confirmingDelete = true;
  const char* options[] = {tr(STR_CANCEL), tr(STR_DELETE)};
  confirmPopup.show(tr(STR_DELETE_CLIPPING_CONFIRM), options, 2, 0, [this](const int index) {
    confirmingDelete = false;
    if (index == 1) deleteSelected();
    requestUpdate();
  });
  requestUpdate();
}

void EpubReaderClippingListActivity::deleteSelected() {
  bool empty;
  {
    RenderLock lock;
    if (nav.selected < 0 || nav.selected >= listCount()) return;
    if (!CLIPPINGS.removeClippingAt(static_cast<size_t>(nav.selected))) {
      LOG_ERR("CLIP", "Failed to delete clipping %d", static_cast<int>(nav.selected));
      return;
    }
    closeRouting();
    rebuildRows();
    empty = listCount() == 0;
    if (!empty && nav.selected >= listCount()) nav.selected = listCount() - 1;
  }
  if (empty) {
    finish();
    return;
  }
  requestUpdate();
}

bool EpubReaderClippingListActivity::handleCustomInput() {
  if (confirmPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (confirmingDelete) {
    confirmingDelete = false;
    requestUpdate();
    return true;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    UiAppHost::routeTouch(mappedInput, true);
    changePage(swipe == MappedInputManager::SwipeDir::Up ? 1 : -1);
    return true;
  }
  return false;
}

void EpubReaderClippingListActivity::pageAction(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<EpubReaderClippingListActivity*>(user);
  if (!self->confirmPopup.isActive() && (event.value == -1 || event.value == 1)) self->changePage(event.value);
}

void EpubReaderClippingListActivity::changePage(const int direction) {
  {
    RenderLock lock;
    const int total = listCount();
    if (total <= 0) return;
    const int rows = pageRows.load();
    const int selected = nav.selected.load();
    const int next = clippingListLayout::pageSelection(selected, total, rows, direction);
    if (next == selected) return;
    app.clearTapFlash();
    closeRouting();
    nav.selected = next;
  }
  requestUpdate();
}

void EpubReaderClippingListActivity::moveNote(const int direction) {
  {
    RenderLock lock;
    const int total = listCount();
    if (total <= 0) return;
    const int selected = nav.selected.load();
    const int next = std::clamp(selected + direction, 0, total - 1);
    if (next == selected) return;
    const int rows = pageRows.load();
    if (next / rows != selected / rows) closeRouting();
    nav.selected = next;
  }
  requestUpdate();
}

void EpubReaderClippingListActivity::navigateButtons() {
  buttonNavigator.onNextPress([this] { moveNote(1); });
  buttonNavigator.onPreviousPress([this] { moveNote(-1); });
  buttonNavigator.onNextContinuous([this] { changePage(1); });
  buttonNavigator.onPreviousContinuous([this] { changePage(-1); });
}

bool EpubReaderClippingListActivity::handleButtons() {
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, ENTER_DELETE_MODE_MS)) {
    showDeleteConfirmation();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    openSelected();
    return true;
  }
  return false;
}

void EpubReaderClippingListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  if (listCount() == 0) {
    screen.centeredText(tr(STR_NO_CLIPPINGS), screen.theme().bodyText);
    return;
  }

  if (!mappedInput.hasTouch()) {
    const int helpHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const fui::Rect band = screen.takeBottom(static_cast<int16_t>(helpHeight + metrics.verticalSpacing));
    GUI.drawHelpText(renderer, Rect{band.x, band.y + metrics.verticalSpacing, band.width, helpHeight},
                     tr(STR_HOLD_SELECT_TO_DELETE));
  }

  const auto& theme = screen.theme();
  const int16_t controlHeight = std::max<int16_t>(theme.rowHeight, theme.minTouchSize);
  const fui::Rect footer = screen.takeBottom(controlHeight, theme.spaceLg);

  fui::ListProps props;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  props.labelText = theme.bodyText;
  props.labelText.maxLines = 1;
  props.labelText.bold = true;
  props.subtitleText = theme.smallText;
  props.subtitleText.maxLines = 1;
  props.scrollIndicator = false;
  props = screen.resolveListProps(props);
  // A fixed preview height makes page boundaries independent of note length.
  const int rows = clippingListLayout::configureRows(props, screen.target(), screen.body());
  const int total = listCount();
  const int selected = std::clamp(nav.selected.load(), 0, total - 1);
  const auto page = clippingListLayout::pageFor(selected, total, rows);
  pageRows.store(rows);

  const int16_t third = footer.width / 3;
  const fui::Rect left{footer.x, footer.y, third, footer.height};
  const fui::Rect middle{static_cast<int16_t>(footer.x + third), footer.y, third, footer.height};
  const fui::Rect right{static_cast<int16_t>(middle.right()), footer.y,
                        static_cast<int16_t>(footer.right() - middle.right()), footer.height};
  fui::ButtonProps button;
  button.action = ACTION_PAGE;
  button.text = theme.titleText;
  button.text.bold = true;
  button.label = "<";
  button.value = -1;
  button.enabled = page.number > 1;
  screen.button(button, left);
  button.label = ">";
  button.value = 1;
  button.enabled = page.number < page.total;
  screen.button(button, right);
  char pageNumber[24];
  snprintf(pageNumber, sizeof(pageNumber), "%d / %d", page.number, page.total);
  auto pageStyle = theme.bodyText;
  pageStyle.align = fui::TextAlign::Center;
  screen.target().text(middle, pageNumber, pageStyle);

  refreshRowWindow(page.first, page.count);
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(page.count);
  props.selectedIndex = static_cast<int16_t>(selected - page.first);
  screen.list(props);
}

void EpubReaderClippingListActivity::render(RenderLock&& lock) {
  if (confirmPopup.processRender(renderer, mappedInput)) return;
  if (initialListRender && listCount() > 0) {
    renderer.clearScreen();
    GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  }
  initialListRender = false;
  UiListActivity::render(std::move(lock));
}

