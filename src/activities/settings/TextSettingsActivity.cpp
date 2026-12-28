#include "TextSettingsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "ReaderFontSizes.h"
#include "ReaderLineSpacing.h"
#include "SdCardFontSystem.h"
#include "TextSettingsPreview.h"
#include "components/UITheme.h"
#include <Epub/HeadingSpacing.h>
#include <Epub/ReaderStyleOptions.h>

#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
// Tab labels for Font | Size | Layout | Style.
constexpr StrId TAB_NAME_IDS[] = {StrId::STR_FONT, StrId::STR_SIZE, StrId::STR_LAYOUT, StrId::STR_STYLE};

constexpr StrId LAYOUT_ROW_NAME_IDS[] = {
    StrId::STR_LINE_SPACING, StrId::STR_WORD_SPACING, StrId::STR_OPTICAL_MARGIN, StrId::STR_EXTRA_SPACING,
    StrId::STR_HEADING_SIZE, StrId::STR_HEADING_SPACING_BEFORE, StrId::STR_HEADING_SPACING, StrId::STR_PARAGRAPH_INDENTATION,
    StrId::STR_WIDOW_ORPHAN_CONTROL, StrId::STR_ALIGNMENT, StrId::STR_SCREEN_MARGIN};
constexpr StrId STYLE_ROW_NAME_IDS[] = {StrId::STR_FOCUS_READING, StrId::STR_HYPHENATION_NO_PREVIEW,
                                        StrId::STR_HYPHENATION_NO_PREVIEW, StrId::STR_HYPHENATION_NO_PREVIEW,
                                        StrId::STR_EMBEDDED_STYLE_NO_PREVIEW, StrId::STR_TEXT_AA_NO_PREVIEW,
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
                                        StrId::STR_READER_INK_WEIGHT,
#endif
#if CROSSPOINT_VECTOR_FONTS
                                        StrId::STR_PUBLISHER_FONTS,
#endif
                                        StrId::STR_FIXED_DIALOGUE_SPACING, StrId::STR_LETTER_SPACING_OPTIMIZATION,
                                        StrId::STR_OPTIMIZATION_THRESHOLD};
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
constexpr StrId INK_WEIGHT_IDS[] = {StrId::STR_INK_THINNER, StrId::STR_INK_SLIGHTLY_THINNER, StrId::STR_INK_ORIGINAL,
                                    StrId::STR_INK_SLIGHTLY_THICKER, StrId::STR_INK_THICKER};
#endif
#if CROSSPOINT_VECTOR_FONTS
constexpr StrId PUBLISHER_FONTS_IDS[] = {StrId::STR_STATE_OFF, StrId::STR_PUBLISHER_FONTS_ACCENTS,
                                         StrId::STR_PUBLISHER_FONTS_ALL};
#endif

int findCurrentFontIndex(const SdCardFontRegistry* registry, const char* sdFontFamilyName, uint8_t fontFamily) {
  if (sdFontFamilyName[0] != '\0' && registry) {
    const auto& families = registry->getFamilies();
    const auto family = std::find_if(families.begin(), families.end(), [sdFontFamilyName](const auto& candidate) {
      return candidate.name == sdFontFamilyName;
    });
    if (family != families.end()) {
      return CrossPointSettings::BUILTIN_FONT_COUNT + static_cast<int>(family - families.begin());
    }
  }

  return fontFamily < CrossPointSettings::BUILTIN_FONT_COUNT ? fontFamily : 0;
}

constexpr StrId EMBEDDED_STYLE_IDS[] = {StrId::STR_STATE_OFF, StrId::STR_STATE_ON, StrId::STR_STYLE_PARTIAL};
constexpr StrId EMBEDDED_STYLE_PICKER_IDS[] = {StrId::STR_STATE_OFF, StrId::STR_STYLE_PARTIAL, StrId::STR_STATE_ON};
constexpr uint8_t EMBEDDED_STYLE_PICKER_MODES[] = {readerStyle::Off, readerStyle::Partial, readerStyle::Full};
static_assert(std::size(EMBEDDED_STYLE_PICKER_IDS) == std::size(EMBEDDED_STYLE_PICKER_MODES));
constexpr StrId WORD_SPACING_IDS[] = {StrId::STR_SPACING_50_PERCENT, StrId::STR_MIN_SPACE_60, StrId::STR_MIN_SPACE_70,
    StrId::STR_MIN_SPACE_80, StrId::STR_MIN_SPACE_90, StrId::STR_SPACING_100_PERCENT};
constexpr StrId ALIGNMENT_IDS[] = {StrId::STR_JUSTIFY, StrId::STR_ALIGN_LEFT, StrId::STR_CENTER, StrId::STR_ALIGN_RIGHT,
                                   StrId::STR_BOOK_S_STYLE};
constexpr int WORD_SPACING_MIN = CrossPointSettings::WORD_SPACING_MIN;
constexpr int WORD_SPACING_MAX = CrossPointSettings::WORD_SPACING_MAX;
constexpr int WORD_SPACING_STEP = CrossPointSettings::WORD_SPACING_STEP;
static_assert(std::size(WORD_SPACING_IDS) == (WORD_SPACING_MAX - WORD_SPACING_MIN) / WORD_SPACING_STEP + 1);
}  // namespace

TextSettingsActivity::TextSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           const SdCardFontRegistry* registry, Tab initialTab)
    : UiTabListActivity("TextSettings", renderer, mappedInput), registry_(registry), tab_(initialTab) {}

const char* TextSettingsActivity::tabLabel(const int index) const { return I18N.get(TAB_NAME_IDS[index]); }

void TextSettingsActivity::onEnter() {
  UiTabListActivity::onEnter();
  lastUsedTab_ = tab_;

  metrics_ = UITheme::getInstance().getMetrics();
  const Rect safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int safeBottom = safeArea.y + safeArea.height;
  afterHeader = safeArea.y + metrics_.topPadding + metrics_.headerHeight + metrics_.verticalSpacing;
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
  afterHeader -= metrics_.verticalSpacing;
#endif
  const int usableHeight = safeBottom - afterHeader - metrics_.verticalSpacing;
  previewHeight = usableHeight * metrics_.previewHeightPercent / 100;

  fonts_.clear();
  fonts_.reserve(CrossPointSettings::BUILTIN_FONT_COUNT + (registry_ ? registry_->getFamilyCount() : 0));
  fonts_.push_back({I18N.get(StrId::STR_NOTO_SANS), true, static_cast<uint8_t>(CrossPointSettings::NOTOSANS)});
  if (registry_) {
    const auto& families = registry_->getFamilies();
    for (int i = 0; i < static_cast<int>(families.size()); i++) {
      fonts_.push_back({families[i].name, false, static_cast<uint8_t>(CrossPointSettings::BUILTIN_FONT_COUNT + i)});
    }
  }

  rebuildSizeList();

  currentFamilyIndex_ = findCurrentFontIndex(registry_, SETTINGS.sdFontFamilyName, SETTINGS.fontFamily);
  // Per-tab ring positions (0 = tab bar, 1..N = row). The base reset each
  // tab's nav with followOnBuild armed, so each tab's first build shows its
  // remembered selection (Family/Size open on the current item).
  for (auto& n : tabNavs) n.selected = 1;  // default to the first list row
  tabNavs[static_cast<int>(Tab::Family)].selected = currentFamilyIndex_ + 1;
  tabNavs[static_cast<int>(Tab::Size)].selected = currentSizeIndex_ + 1;
  tabNavs[static_cast<int>(tab_)].selected = 0;  // screen opens with the tab bar focused, not a list row

  rebuildRowItems();
}

// Rebuilds rowItems_ (label + actionValue) for the active tab. Structural —
// call only when tab_ or its backing data (fonts_/sizes_) changes, never from
// buildScreen(), which just refreshes rowValues_/rowItems_[].value in place.
void TextSettingsActivity::rebuildRowItems() {
  static_assert(std::size(LAYOUT_ROW_NAME_IDS) == static_cast<size_t>(LayoutRow::Count));
  static_assert(std::size(STYLE_ROW_NAME_IDS) == static_cast<size_t>(StyleRow::Count));
  const int count = listCount();
  rowValues_.assign(count, std::string());
  rowItems_.clear();
  rowItems_.reserve(count);
  for (int i = 0; i < count; i++) {
    fui::ListItem item;
    switch (tab_) {
      case Tab::Family:
        item.label = fonts_[i].name.c_str();
        break;
      case Tab::Size:
        item.label = sizes_[i].name.c_str();
        break;
      case Tab::Layout:
        item.label = I18N.get(LAYOUT_ROW_NAME_IDS[i]);
        break;
      case Tab::Style:
        item.label = i == static_cast<int>(StyleRow::HyphenationThreshold)
                         ? (I18N.getLanguage() == Language::HU ? "Elválasztási küszöb" : "Hyphenation threshold")
                     : i == static_cast<int>(StyleRow::SoftHyphen)
                         ? (I18N.getLanguage() == Language::HU ? "Beágyazott elválasztás" : "Embedded hyphenation")
                         : I18N.get(STYLE_ROW_NAME_IDS[i]);
        break;
      default:
        break;
    }
    item.actionValue = static_cast<int16_t>(i);
    rowItems_.push_back(item);
  }
}

// The selectable sizes belong to the active family, so this runs on entry and
// again after every family change. A family change goes through ensureLoaded(),
// which snaps SETTINGS.fontPointSize into the new family's set — but entry does
// not, so the highlight is resolved by snapping rather than by exact match.
void TextSettingsActivity::rebuildSizeList() {
  const std::vector<uint8_t> points = readerFontPointSizes(registry_, SETTINGS.sdFontFamilyName);

  // The stored size can still sit outside this family's set — e.g. the family
  // was deleted while selected, or the card was swapped. Highlight the size the
  // reader actually renders, which getReaderFontId() resolves the same way.
  const uint8_t selectedPt = snapToNearestPointSize(points, SETTINGS.fontPointSize);

  sizes_.clear();
  sizes_.reserve(points.size());
  currentSizeIndex_ = 0;
  for (const uint8_t pt : points) {
    // "pt" is deliberately not translated: it is the typographic unit symbol,
    // written the same way in every language CrossPoint ships.
    char label[12];
    snprintf(label, sizeof(label), "%u pt", pt);
    if (pt == selectedPt) currentSizeIndex_ = static_cast<int>(sizes_.size());
    sizes_.push_back({label, pt});
  }
}

void TextSettingsActivity::onTabAction(const int index) {
  if (optionPopup_.isActive()) return;
  if (tab_ != static_cast<Tab>(index)) {
    tab_ = static_cast<Tab>(index);
    lastUsedTab_ = tab_;
    rebuildRowItems();
    auto& n = activeNav();
    n.selected = 0;          // tab taps land with the tab bar focused (legacy tap behavior)
    n.followOnBuild = true;  // pull the new tab's viewport to its remembered selection
    requestUpdate();
  }
  // The switched-to tab repaints as the selected pill; a flash overlay on top
  // of it just repaints the pill in the focused style.
  app.clearTapFlash();
}

void TextSettingsActivity::activateIndex(const int index) {
  if (optionPopup_.isActive()) return;
  // Most rows repaint a different surface (popup, preview, new value);
  // a lingering tap flash would gray an unrelated element.
  app.clearTapFlash();
  activateRow(index);
}

bool TextSettingsActivity::handleCustomInput() {
  return optionPopup_.handleInput(mappedInput, [this] { requestUpdate(); });
}

bool TextSettingsActivity::handleButtons() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return true;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (ringPos() == 0) {
      switchTab();
    } else {
      activateRow(ringPos() - 1);
    }
    return true;
  }

  return false;
}

void TextSettingsActivity::buildScreen(UiScreen& screen) {
  const Rect safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int tabTop = afterHeader + previewHeight;
  const int rightInset = renderer.getScreenWidth() - (safeArea.x + safeArea.width);
  const int bottomInset = renderer.getScreenHeight() - (safeArea.y + safeArea.height);
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(tabTop), static_cast<int16_t>(rightInset),
                                                static_cast<int16_t>(bottomInset), static_cast<int16_t>(safeArea.x)});

  buildTabBar(screen);

  // rowItems_ (label/actionValue) was built by rebuildRowItems() when the tab
  // was last switched; only the live value text needs refreshing here, by
  // assigning into the existing rowValues_ strings (no vector growth) rather
  // than building a new items/values vector on every render.
  const int count = listCount();
  for (int i = 0; i < count; i++) {
    switch (tab_) {
      case Tab::Family:
        rowValues_[i] = (i == currentFamilyIndex_) ? tr(STR_SELECTED) : "";
        break;
      case Tab::Size:
        rowValues_[i] = (i == currentSizeIndex_) ? tr(STR_SELECTED) : "";
        break;
      case Tab::Layout:
        rowValues_[i] = layoutValueText(i);
        break;
#if CROSSPOINT_VECTOR_FONTS
      case Tab::Style:
        if (i == static_cast<int>(StyleRow::PublisherFonts)) {
          const uint8_t v = SETTINGS.publisherFonts;
          rowValues_[i] = I18N.get(v < std::size(PUBLISHER_FONTS_IDS) ? PUBLISHER_FONTS_IDS[v] : StrId::STR_STATE_OFF);
        }
        break;
#endif
      default:
        break;
    }
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
    if (tab_ == Tab::Style && i == static_cast<int>(StyleRow::InkWeight)) {
      const auto v = SETTINGS.readerInkWeight;
      rowValues_[i] = I18N.get(v < std::size(INK_WEIGHT_IDS) ? INK_WEIGHT_IDS[v] : StrId::STR_INK_ORIGINAL);
    }
#endif
    if (tab_ == Tab::Style && i == static_cast<int>(StyleRow::HyphenationThreshold)) {
      static constexpr const char* values[] = {"1-1", "1-2", "2-2", "2-3", "3-3"};
      rowValues_[i] = values[std::min<uint8_t>(SETTINGS.hyphenationThreshold, 4)];
    } else if (tab_ == Tab::Style && i == static_cast<int>(StyleRow::SoftHyphen)) {
      rowValues_[i] = I18N.get(SETTINGS.softHyphenEnabled ? StrId::STR_STATE_ON : StrId::STR_STATE_OFF);
    } else if (tab_ == Tab::Style && i == static_cast<int>(StyleRow::EmbeddedStyle)) {
      const auto mode = SETTINGS.embeddedStyle;
      rowValues_[i] = I18N.get(EMBEDDED_STYLE_IDS[mode < std::size(EMBEDDED_STYLE_IDS) ? mode : readerStyle::Full]);
    } else if (tab_ == Tab::Style && i == static_cast<int>(StyleRow::FixedDialogue)) {
      rowValues_[i] = I18N.get(SETTINGS.fixedDialogueSpacing ? StrId::STR_STATE_ON : StrId::STR_STATE_OFF);
    } else if (tab_ == Tab::Style && i == static_cast<int>(StyleRow::LetterSpacingOptimization)) {
      rowValues_[i] = I18N.get(SETTINGS.letterSpacingOptimization ? StrId::STR_STATE_ON : StrId::STR_STATE_OFF);
    } else if (tab_ == Tab::Style && i == static_cast<int>(StyleRow::OptimizationThreshold)) {
      rowValues_[i] = std::to_string(SETTINGS.letterSpacingOptimizationThreshold) + "%";
    }
    rowItems_[i].value = rowValues_[i].empty() ? nullptr : rowValues_[i].c_str();
    if (tab_ == Tab::Style && rowValues_[i].empty()) {
      GUI.setCheckboxRow(rowItems_[i], styleRowChecked(i));

    }
  }

  fui::ListProps props;
  props.items = rowItems_.data();
  props.count = static_cast<uint16_t>(rowItems_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;               // air between the value and the row edge
  // Titles match the value's font size (smallText) so both sides of a row
  // read as one unit; labels that still don't fit wrap onto a second line.
  // maxLines=2 also marks the style explicitly set (see SettingsActivity).
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
  // Keep layout and style tabs equally spaced below the preview.
  if (tab_ == Tab::Layout || tab_ == Tab::Style || tab_ == Tab::Size) {
    props.rowHeight = 39;
    props.rowGap = 0;
  }
#endif
  syncTabListViewport(screen, props);
  screen.list(props);
}

const char* TextSettingsActivity::confirmLabelText() const {
  if (ringPos() == 0) {
    // Confirm on the tab bar advances to the next tab.
    return I18N.get(TAB_NAME_IDS[(static_cast<int>(tab_) + 1) % static_cast<int>(Tab::Count)]);
  }
  switch (tab_) {
    case Tab::Layout:
      return tr(STR_SELECT);
    case Tab::Style:
      if (ringPos() - 1 == static_cast<int>(StyleRow::OptimizationThreshold) ||
          ringPos() - 1 == static_cast<int>(StyleRow::EmbeddedStyle)) return tr(STR_SELECT);
#if CROSSPOINT_VECTOR_FONTS
      if (ringPos() - 1 == static_cast<int>(StyleRow::PublisherFonts)) return tr(STR_SELECT);
#endif
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
      if (ringPos() - 1 == static_cast<int>(StyleRow::InkWeight)) return tr(STR_SELECT);
#endif
      return tr(STR_TOGGLE);
    default:
      return tr(STR_SELECT);
  }
}

void TextSettingsActivity::drawChrome() {
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), tr(STR_TEXT_SETTINGS));

  const char* familyName = (currentFamilyIndex_ >= 0 && currentFamilyIndex_ < static_cast<int>(fonts_.size()))
                               ? fonts_[currentFamilyIndex_].name.c_str()
                               : "";
  const char* sizeName = (currentSizeIndex_ >= 0 && currentSizeIndex_ < static_cast<int>(sizes_.size()))
                             ? sizes_[currentSizeIndex_].name.c_str()
                             : "";
  char labelBuf[128];
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
  snprintf(labelBuf, sizeof(labelBuf), "\"%s, %s\"", familyName, sizeName);
#else
  snprintf(labelBuf, sizeof(labelBuf), "%s \"%s, %s\"", tr(STR_PREVIEW), familyName, sizeName);
#endif
  const Rect safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  int previewLimit = previewHeight;
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
  // Recompute the maximum from the available area, not the last rendered height.
  const int usableHeight = safeArea.y + safeArea.height - afterHeader - metrics_.verticalSpacing;
  previewLimit = std::max(0, usableHeight * metrics_.previewHeightPercent / 100);
#endif
  const Rect previewBounds{safeArea.x, afterHeader, safeArea.width, previewLimit};
  const auto [savedX, savedY, savedWidth, savedHeight] = renderer.getClipRect();
  const int clipLeft = std::max(previewBounds.x, savedX);
  const int clipTop = std::max(previewBounds.y, savedY);
  const int clipRight = std::min(previewBounds.x + previewBounds.width, savedX + savedWidth);
  const int clipBottom = std::min(previewBounds.y + previewBounds.height, savedY + savedHeight);
  renderer.setClipRect(clipLeft, clipTop, std::max(0, clipRight - clipLeft), std::max(0, clipBottom - clipTop));
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
  previewHeight = textsettings::renderPreview(renderer, previewLayout_, metrics_.previewPadding,
                                              18, previewBounds, labelBuf, 3);
#else
  textsettings::renderPreview(renderer, previewLayout_, metrics_.previewPadding, metrics_.verticalSpacing,
                              previewBounds, labelBuf);
#endif
  renderer.setClipRect(savedX, savedY, savedWidth, savedHeight);
}

void TextSettingsActivity::drawFooter() {
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), confirmLabelText(), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void TextSettingsActivity::render(RenderLock&& lock) {
  if (optionPopup_.processRender(renderer, mappedInput)) return;  // picker draws over everything
  UiListActivity::render(std::move(lock));
}

// Font switching runs on the main task from loop(), which deliberately holds no
// RenderLock. ensureLoaded() deletes the resident SdCardFont before loading the
// next one, and the render task walks that same object inside the preview's
// prewarmCache() — so without this lock a font switch can free the mini glyph
// arrays out from under prewarmStyle() (crash: null s.miniGlyphs mid-read/sort).
void TextSettingsActivity::applyFamily(int listIndex) {
  RenderLock lock;
  const auto& font = fonts_[listIndex];
  if (font.isBuiltin) {
    SETTINGS.fontFamily = font.settingIndex;
    SETTINGS.sdFontFamilyName[0] = '\0';
    sdFontSystem.ensureLoaded(renderer, /*retryUnavailable=*/false);
    currentFamilyIndex_ = listIndex;
  } else if (registry_) {
    if (registry_->findFamily(font.name)) {
      strncpy(SETTINGS.sdFontFamilyName, font.name.c_str(), sizeof(SETTINGS.sdFontFamilyName) - 1);
      SETTINGS.sdFontFamilyName[sizeof(SETTINGS.sdFontFamilyName) - 1] = '\0';
      sdFontSystem.ensureLoaded(renderer, /*retryUnavailable=*/false);
      currentFamilyIndex_ = listIndex;
    }
  }

  if (currentFamilyIndex_ != listIndex) return;  // switch failed — keep the old size list

  // The new family ships its own set of point sizes, and ensureLoaded() may have
  // snapped the selection into it, so the Size tab's list and its nav position
  // both have to be rebuilt.
  rebuildSizeList();
  tabNavs[static_cast<int>(Tab::Size)].selected = currentSizeIndex_ + 1;
}

void TextSettingsActivity::activateRow(int row) {
  switch (tab_) {
    case Tab::Family:
      if (row != currentFamilyIndex_ || (fonts_[row].isBuiltin && SETTINGS.sdFontFamilyName[0] != '\0')) {
        applyFamily(row);
        // Persist immediately (like SettingsActivity's per-change saves): the
        // parent's result callback only runs on a normal finish(), so relying
        // on it loses the change when this screen is left via the home
        // gesture/key or a sleep. Saved here, not inside applyFamily, so the
        // SD write happens outside its RenderLock.
        if (currentFamilyIndex_ == row) {
          SETTINGS.saveToFile();
        }
        requestUpdate();
      }
      break;
    case Tab::Size:
      if (row != currentSizeIndex_) {
        applySize(row);
        SETTINGS.saveToFile();
        requestUpdate();
      }
      break;
    case Tab::Layout:
      confirmLayoutRow(row);
      break;
    case Tab::Style:
      confirmStyleRow(row);
      break;
    default:
      break;
  }
}

// Same RenderLock rationale as applyFamily(): a size change reloads the SD font
// file, which frees and replaces the SdCardFont the render task may be reading.
void TextSettingsActivity::applySize(int listIndex) {
  RenderLock lock;

  currentSizeIndex_ = listIndex;
  SETTINGS.fontPointSize = sizes_[listIndex].pointSize;
  sdFontSystem.ensureLoaded(renderer, /*retryUnavailable=*/false);
}

void TextSettingsActivity::confirmLayoutRow(int row) {
  switch (static_cast<LayoutRow>(row)) {
    case LayoutRow::ParaSpacing: {
      std::vector<std::string> options{tr(STR_STATE_OFF), "0%", "25%", "50%", "75%", "100%"};
      optionPopup_.show(StrId::STR_EXTRA_SPACING, options, SETTINGS.extraParagraphSpacing ? SETTINGS.extraParagraphSpacingPercent / 25 + 1 : 0, [](int idx) {
        SETTINGS.extraParagraphSpacing = idx != 0;
        SETTINGS.extraParagraphSpacingPercent = idx <= 1 ? 0 : (idx - 1) * 25;
        SETTINGS.saveToFile();
      });
      requestUpdate();
      break;
    }
    case LayoutRow::HeadingSize: {
      std::vector<std::string> options;
      options.reserve(std::size(readerStyle::kHeadingSizes));
      int selected = 0;
      for (const auto percent : readerStyle::kHeadingSizes) {
        if (percent == SETTINGS.headingSizePercent) selected = static_cast<int>(options.size());
        options.emplace_back(percent == 0 ? tr(STR_HEADING_SIZE_ORIGINAL) : std::to_string(percent) + "%");
      }
      optionPopup_.show(StrId::STR_HEADING_SIZE, options, selected, [](int idx) {
        if (idx >= 0 && static_cast<size_t>(idx) < std::size(readerStyle::kHeadingSizes)) {
          SETTINGS.headingSizePercent = readerStyle::kHeadingSizes[idx];
          SETTINGS.saveToFile();
        }
      });
      requestUpdate();
      break;
    }
    case LayoutRow::HeadingSpacingBefore: {
      std::vector<std::string> options;
      options.reserve(std::size(headingSpacing::kOptions));
      int selected = 0;
      for (const auto percent : headingSpacing::kOptions) {
        if (percent == SETTINGS.headingSpacingBeforePercent) selected = static_cast<int>(options.size());
        options.emplace_back(percent == 0 ? tr(STR_STATE_OFF) : std::to_string(percent) + "%");
      }
      optionPopup_.show(StrId::STR_HEADING_SPACING_BEFORE_PICKER, options, selected, [](int idx) {
        if (idx >= 0 && static_cast<size_t>(idx) < std::size(headingSpacing::kOptions)) {
          SETTINGS.headingSpacingBeforePercent = headingSpacing::kOptions[idx];
          SETTINGS.saveToFile();
        }
      });
      requestUpdate();
      break;
    }
    case LayoutRow::HeadingSpacing: {
      std::vector<std::string> options;
      options.reserve(std::size(headingSpacing::kOptions));
      int selected = 0;
      for (const auto percent : headingSpacing::kOptions) {
        if (percent == SETTINGS.headingSpacingPercent) selected = static_cast<int>(options.size());
        options.emplace_back(percent == 0 ? tr(STR_STATE_OFF) : std::to_string(percent) + "%");
      }
      optionPopup_.show(StrId::STR_HEADING_SPACING_PICKER, options, selected, [](int idx) {
        if (idx >= 0 && static_cast<size_t>(idx) < std::size(headingSpacing::kOptions)) {
          SETTINGS.headingSpacingPercent = headingSpacing::kOptions[idx];
          SETTINGS.saveToFile();
        }
      });
      requestUpdate();
      break;
    }
    case LayoutRow::WidowOrphanControl:
      SETTINGS.widowOrphanControl = !SETTINGS.widowOrphanControl;
      SETTINGS.saveToFile();
      requestUpdate();
      break;
    case LayoutRow::ParaIndentation: {
      std::vector<std::string> options;
      options.reserve(6);
      options.push_back(tr(STR_STATE_OFF));
      for (auto id : {StrId::STR_INDENT_SMALL, StrId::STR_INDENT_MEDIUM, StrId::STR_INDENT_NORMAL, StrId::STR_INDENT_LARGE, StrId::STR_INDENT_EXTRA_LARGE}) options.push_back(I18N.get(id));
      optionPopup_.show(StrId::STR_PARAGRAPH_INDENTATION, options, SETTINGS.paragraphIndentSpaces, [](int idx) {
        SETTINGS.paragraphIndentSpaces = static_cast<uint8_t>(idx);
        SETTINGS.saveToFile();
      });
      requestUpdate();
      break;
    }
    case LayoutRow::LineSpacing:
      optionPopup_.show(StrId::STR_LINE_SPACING, LINE_SPACING_IDS, static_cast<int>(std::size(LINE_SPACING_IDS)),
                        SETTINGS.lineSpacing, [](int idx) {
                          SETTINGS.lineSpacing = static_cast<uint8_t>(idx);
                          SETTINGS.saveToFile();
                        });
      requestUpdate();
      break;
    case LayoutRow::Alignment:
      optionPopup_.show(StrId::STR_ALIGNMENT, ALIGNMENT_IDS, static_cast<int>(std::size(ALIGNMENT_IDS)),
                        SETTINGS.paragraphAlignment, [](int idx) {
                          SETTINGS.paragraphAlignment = static_cast<uint8_t>(idx);
                          SETTINGS.saveToFile();
                        });
      requestUpdate();
      break;
    case LayoutRow::WordSpacing: {
      const int cur = (std::clamp<int>(SETTINGS.wordSpacing, WORD_SPACING_MIN, WORD_SPACING_MAX) - WORD_SPACING_MIN) /
                      WORD_SPACING_STEP;
      optionPopup_.show(StrId::STR_WORD_SPACING, WORD_SPACING_IDS, static_cast<int>(std::size(WORD_SPACING_IDS)), cur,
                        [](int idx) {
                          SETTINGS.wordSpacing = static_cast<uint8_t>(WORD_SPACING_MIN + idx * WORD_SPACING_STEP);
                          SETTINGS.saveToFile();
                        });
      requestUpdate();
      break;
    }
    case LayoutRow::OpticalMargin:
      SETTINGS.opticalMargin = !SETTINGS.opticalMargin;
      SETTINGS.saveToFile();
      requestUpdate();
      break;
    case LayoutRow::ScreenMargin: {
      std::vector<std::string> options;
      options.reserve(8);
      for (int m : CrossPointSettings::SCREEN_MARGIN_VALUES) options.push_back(std::to_string(m));
      const int cur = CrossPointSettings::screenMarginIndex(SETTINGS.screenMargin);
      optionPopup_.show(StrId::STR_SCREEN_MARGIN, options, cur, [](int idx) {
        SETTINGS.screenMargin = CrossPointSettings::SCREEN_MARGIN_VALUES[idx];
        SETTINGS.saveToFile();
      });
      requestUpdate();
      break;
    }

    default:
      break;
  }
}

std::string TextSettingsActivity::layoutValueText(int row) const {
  switch (static_cast<LayoutRow>(row)) {
    case LayoutRow::ParaSpacing: return SETTINGS.extraParagraphSpacing ? std::to_string(SETTINGS.extraParagraphSpacingPercent) + "%" : tr(STR_STATE_OFF);
    case LayoutRow::HeadingSize:
      return SETTINGS.headingSizePercent == 0 ? tr(STR_HEADING_SIZE_ORIGINAL)
                                              : std::to_string(SETTINGS.headingSizePercent) + "%";
    case LayoutRow::HeadingSpacingBefore:
      return SETTINGS.headingSpacingBeforePercent == 0 ? tr(STR_STATE_OFF)
                                                       : std::to_string(SETTINGS.headingSpacingBeforePercent) + "%";
    case LayoutRow::HeadingSpacing:
      return SETTINGS.headingSpacingPercent == 0 ? tr(STR_STATE_OFF)
                                                 : std::to_string(SETTINGS.headingSpacingPercent) + "%";
    case LayoutRow::WidowOrphanControl: return SETTINGS.widowOrphanControl ? tr(STR_STATE_ON) : tr(STR_STATE_OFF);
    case LayoutRow::LineSpacing: {
      const uint8_t v = SETTINGS.lineSpacing;
      return I18N.get(LINE_SPACING_IDS[v < std::size(LINE_SPACING_IDS) ? v : CrossPointSettings::LINE_SPACING_120]);
    }
    case LayoutRow::ParaIndentation: {
      const int spaces = std::clamp<int>(SETTINGS.paragraphIndentSpaces, 0, 5);
      constexpr StrId labels[] = {StrId::STR_STATE_OFF, StrId::STR_INDENT_SMALL, StrId::STR_INDENT_MEDIUM, StrId::STR_INDENT_NORMAL, StrId::STR_INDENT_LARGE, StrId::STR_INDENT_EXTRA_LARGE};
      return I18N.get(labels[spaces]);
    }
    case LayoutRow::Alignment: {
      const uint8_t v = SETTINGS.paragraphAlignment;
      return v < std::size(ALIGNMENT_IDS) ? I18N.get(ALIGNMENT_IDS[v]) : I18N.get(StrId::STR_JUSTIFY);
    }
    case LayoutRow::WordSpacing:
      return std::to_string(SETTINGS.wordSpacing) + "%";
    case LayoutRow::OpticalMargin:
      return I18N.get(SETTINGS.opticalMargin ? StrId::STR_STATE_ON : StrId::STR_STATE_OFF);
    case LayoutRow::ScreenMargin:
      return std::to_string(SETTINGS.screenMargin);

    default:
      return "";
  }
}

void TextSettingsActivity::confirmStyleRow(int row) {
  switch (static_cast<StyleRow>(row)) {
    case StyleRow::FocusReading:
      SETTINGS.focusReadingEnabled = !SETTINGS.focusReadingEnabled;
      break;
    case StyleRow::Hyphenation:
      SETTINGS.hyphenationEnabled = !SETTINGS.hyphenationEnabled;
      break;
    case StyleRow::HyphenationThreshold: {
      const char* options[] = {"1-1", "1-2", "2-2", "2-3", "3-3"};
      optionPopup_.show(I18N.getLanguage() == Language::HU ? "Elválasztási küszöb" : "Hyphenation threshold",
                        options, 5, std::min<int>(SETTINGS.hyphenationThreshold, 4), [](int idx) {
                          if (idx < 0 || idx > 4) return;
                          SETTINGS.hyphenationThreshold = static_cast<uint8_t>(idx);
                          SETTINGS.saveToFile();
                        });
      requestUpdate();
      return;
    }
    case StyleRow::SoftHyphen:
      SETTINGS.softHyphenEnabled = !SETTINGS.softHyphenEnabled;
      break;
    case StyleRow::EmbeddedStyle: {
      int selected = 2;
      for (size_t i = 0; i < std::size(EMBEDDED_STYLE_PICKER_MODES); ++i) {
        if (SETTINGS.embeddedStyle == EMBEDDED_STYLE_PICKER_MODES[i]) selected = static_cast<int>(i);
      }
      optionPopup_.show(StrId::STR_EMBEDDED_STYLE_NO_PREVIEW, EMBEDDED_STYLE_PICKER_IDS,
                        static_cast<int>(std::size(EMBEDDED_STYLE_PICKER_IDS)), selected, [](int idx) {
                          if (idx < 0 || idx >= static_cast<int>(std::size(EMBEDDED_STYLE_PICKER_MODES))) return;
                          SETTINGS.embeddedStyle = EMBEDDED_STYLE_PICKER_MODES[idx];
                          SETTINGS.saveToFile();
                        });
      requestUpdate();
      return;
    }
    case StyleRow::AntiAliasing:
      SETTINGS.textAntiAliasing = !SETTINGS.textAntiAliasing;
      break;
    case StyleRow::FixedDialogue:
      SETTINGS.fixedDialogueSpacing = !SETTINGS.fixedDialogueSpacing;
      break;
    case StyleRow::LetterSpacingOptimization:
      SETTINGS.letterSpacingOptimization = !SETTINGS.letterSpacingOptimization;
      break;
    case StyleRow::OptimizationThreshold: {
      const char* values[] = {"100%", "120%", "140%", "160%", "180%", "200%"};
      const int current = (std::clamp<int>(SETTINGS.letterSpacingOptimizationThreshold, 100, 200) - 100) / 20;
      optionPopup_.show(I18N.get(StrId::STR_OPTIMIZATION_THRESHOLD),
                        values, 6, current, [](int idx) {
                          if (idx < 0 || idx > 5) return;
                          SETTINGS.letterSpacingOptimizationThreshold = static_cast<uint8_t>(100 + 20 * idx);
                          SETTINGS.saveToFile();
                        });
      requestUpdate();
      return;
    }
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
    case StyleRow::InkWeight:
      optionPopup_.show(StrId::STR_READER_INK_WEIGHT, INK_WEIGHT_IDS,
                        static_cast<int>(std::size(INK_WEIGHT_IDS)), SETTINGS.readerInkWeight, [this](int idx) {
                          if (idx < 0 || idx >= static_cast<int>(std::size(INK_WEIGHT_IDS)) ||
                              idx == SETTINGS.readerInkWeight) return;
                          {
                            RenderLock lock;
                            SETTINGS.readerInkWeight = static_cast<uint8_t>(idx);
                            sdFontSystem.ensureLoaded(renderer, /*retryUnavailable=*/false);
                            previewLayout_.key = {};
                          }
                          SETTINGS.saveToFile();
                        });
      requestUpdate();
      return;
#endif
#if CROSSPOINT_VECTOR_FONTS
    case StyleRow::PublisherFonts:
      optionPopup_.show(StrId::STR_PUBLISHER_FONTS, PUBLISHER_FONTS_IDS,
                        static_cast<int>(std::size(PUBLISHER_FONTS_IDS)), SETTINGS.publisherFonts, [](int idx) {
                          SETTINGS.publisherFonts = static_cast<uint8_t>(idx);
                          SETTINGS.saveToFile();
                        });
      requestUpdate();
      return;
#endif

    default:
      return;
  }
  SETTINGS.saveToFile();
  requestUpdate();
}

bool TextSettingsActivity::styleRowChecked(int row) const {
  switch (static_cast<StyleRow>(row)) {
    case StyleRow::FocusReading:
      return SETTINGS.focusReadingEnabled;
    case StyleRow::Hyphenation:
      return SETTINGS.hyphenationEnabled;
    case StyleRow::AntiAliasing:
      return SETTINGS.textAntiAliasing;

    default:
      return false;
  }
}

void TextSettingsActivity::switchTab(const int direction) {
  const bool onTabBar = ringPos() == 0;
  constexpr int count = static_cast<int>(Tab::Count);
  tab_ = static_cast<Tab>((static_cast<int>(tab_) + direction + count) % count);
  lastUsedTab_ = tab_;
  rebuildRowItems();
  auto& n = activeNav();
  if (onTabBar) n.selected = 0;
  n.followOnBuild = true;  // pull the new tab's viewport to its remembered selection
  requestUpdate();
}

int TextSettingsActivity::listCount() const {
  switch (tab_) {
    case Tab::Family:
      return static_cast<int>(fonts_.size());
    case Tab::Size:
      return static_cast<int>(sizes_.size());
    case Tab::Layout:
      return static_cast<int>(LayoutRow::Count);
    case Tab::Style:
      return static_cast<int>(StyleRow::Count);

    default:
      return 0;
  }
}
