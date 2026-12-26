#include "TextSettingsPreview.h"

#include <EpdFontFamily.h>
#include <Epub/ParsedText.h>
#include <Epub/blocks/BlockStyle.h>
#include <Epub/blocks/TextBlock.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <string>
#include <utility>

#include "CrossPointSettings.h"
#include "fontIds.h"

namespace textsettings {

PreviewLayout::PreviewLayout() = default;
PreviewLayout::~PreviewLayout() = default;

namespace {

// Map the paragraph-alignment setting to the engine's CssTextAlign (BOOK_STYLE = justified)
CssTextAlign toCssAlign(uint8_t align) {
  if (align == CrossPointSettings::BOOK_STYLE) return CssTextAlign::Justify;
  return static_cast<CssTextAlign>(align);
}

bool previewHyphenationEnabled() {
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
  return true;
#else
  return SETTINGS.hyphenationEnabled != 0;
#endif
}

// Lay the sample text out through the reader engine into layout.lines
void relayout(PreviewLayout& layout, const GfxRenderer& renderer, int fontId, int textWidth) {
  layout.lines.clear();

  BlockStyle style;
  style.alignment = toCssAlign(SETTINGS.paragraphAlignment);
  style.textAlignDefined = true;  // honor the user's choice; RTL auto-detected from text

  ParsedText parsed(previewHyphenationEnabled(), SETTINGS.focusReadingEnabled != 0, style,
                    SETTINGS.paragraphIndentSpaces);
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
  parsed.setHyphenationLanguageOverride(I18N.getLanguage() == Language::HU ? "hu" : "en");
#endif

  // Feed one space-separated word at a time; addWord handles NFC/CJK/RTL/focus splitting
  const char* text = I18N.get(StrId::STR_FONT_PREVIEW_TEXT);
  std::string word;
  for (const char* p = text;; p++) {
    if (*p == ' ' || *p == '\0') {
      if (!word.empty()) {
        parsed.addWord(word, EpdFontFamily::REGULAR);
        word.clear();
      }
      if (*p == '\0') break;
    } else {
      word.push_back(*p);
    }
  }

  parsed.layoutAndExtractLines(
      renderer, fontId, static_cast<uint16_t>(textWidth),
      [&layout](std::unique_ptr<TextBlock> line, uint32_t) { layout.lines.push_back(std::move(line)); }, true,
      SETTINGS.getCharacterSpacing(), std::min<uint8_t>(SETTINGS.wordSpacing, 100), SIZE_MAX, nullptr,
      SETTINGS.opticalMargin ? SETTINGS.screenMargin : 0, SETTINGS.useLetterSpacingOptimization());
}

}  // namespace

int renderPreview(const GfxRenderer& renderer, PreviewLayout& layout, int previewPadding, int labelGap, Rect bounds,
                  const char* caption, int maxLines) {
  const int top = bounds.y;
  const int height = bounds.height;
  const int left = bounds.x + previewPadding;
  const int width = bounds.width - (previewPadding * 2);
  if (width <= 0 || height <= 0) return std::max(0, height);

  const bool compact = maxLines > 0;
  const int labelH = compact ? std::max(renderer.getTextHeight(UI_10_FONT_ID), renderer.getLineHeight(UI_10_FONT_ID))
                             : renderer.getTextHeight(UI_10_FONT_ID);
  const int topPadding = compact ? 0 : previewPadding;
  const int bottomPadding = compact ? 18 : previewPadding;
  const int labelReserved = labelH + labelGap + bottomPadding;
  const int labelY = top + height - bottomPadding - labelH;
  const int captionX = compact ? left + SETTINGS.screenMargin : left;
  if (!compact) renderer.drawText(UI_10_FONT_ID, left, labelY, caption);

  // The compact caption follows the last rendered line, not the pane bottom.
  const auto finish = [&](int textBottom) {
    if (!compact) return height;
    const int captionY = std::max(top, std::min(labelY, textBottom + labelGap));
    renderer.drawText(UI_10_FONT_ID, captionX, captionY, caption);
    return std::clamp(captionY + labelH + bottomPadding - top, 0, height);
  };

  const int fontId = SETTINGS.getReaderFontId();
  if (fontId == 0) return finish(top);

  const int lineH = compact ? std::max(renderer.getTextHeight(fontId), renderer.getLineHeight(fontId))
                            : renderer.getTextHeight(fontId);
  if (lineH <= 0) return finish(top);

  const int textLeft = left + SETTINGS.screenMargin;
  const int textWidth = width - 2 * SETTINGS.screenMargin;
  if (textWidth <= 0) return finish(top);

  const float compression = SETTINGS.getReaderLineCompression();
  const int lineAdvance = std::max(1, renderer.getLineHeight(fontId, compression));
  const int paragraphGap = SETTINGS.extraParagraphSpacing ? lineAdvance / 2 : 0;

  // Re-lay-out (and re-prewarm glyphs) only when a layout-affecting setting or the
  // geometry changed; else reuse the cache. The prewarm inputs are (fontId, constant
  // sample text, styleMask<-focusReading), all of which are key fields, so a matching
  // key means an identical prewarm call. This relies on nothing else evicting the SD
  // glyph cache while this activity is up — true today: the only evictor is
  // FontCacheManager::PrewarmScope, used solely by the reader/dictionary activities.
  const PreviewKey key{.fontId = fontId,
                       .fontPointSize = SETTINGS.fontPointSize,
                       .screenMargin = SETTINGS.screenMargin,
                       .textWidth = textWidth,
                       .lineCompression = compression,
                       .alignment = SETTINGS.paragraphAlignment,
                       .extraParagraphSpacing = SETTINGS.extraParagraphSpacing != 0,
                       .paragraphIndentSpaces = SETTINGS.paragraphIndentSpaces,
                       .characterSpacing = SETTINGS.getCharacterSpacing(),
                       .wordSpacingPercent = SETTINGS.wordSpacing,
                       .opticalMarginPixels = static_cast<uint16_t>(SETTINGS.opticalMargin ? SETTINGS.screenMargin : 0),
                       .optimizeLetterSpacing = SETTINGS.useLetterSpacingOptimization(),
                       .focusReading = SETTINGS.focusReadingEnabled != 0,
                       .hyphenation = previewHyphenationEnabled()};
  if (key != layout.key) {
    if (auto* fcm = renderer.getFontCacheManager()) {
      fcm->prewarmCache(fontId, I18N.get(StrId::STR_FONT_PREVIEW_TEXT), SETTINGS.focusReadingEnabled ? 0x03 : 0x01);
    }
    relayout(layout, renderer, fontId, textWidth);
    layout.key = key;
  }

  // Draw the sample twice so the paragraph gap is visible
  int y = top + topPadding;
  int textBottom = top;
  int drawnLines = 0;
  const int textBottomLimit = top + height - labelReserved;
  for (int paragraph = 0; paragraph < 2; paragraph++) {
    for (const auto& line : layout.lines) {
      if ((compact && drawnLines >= maxLines) || y + lineH > textBottomLimit) return finish(textBottom);
      line->render(renderer, fontId, textLeft, y);
      textBottom = y + lineH;
      ++drawnLines;
      y += lineAdvance;
    }
    y += paragraphGap;
  }
  return finish(textBottom);
}

}  // namespace textsettings
