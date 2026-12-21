#include "RoundedRaffTheme.h"

#include "RoundedRaffHomeAlignment.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "components/UITheme.h"
#include "components/icons/cover.h"
#include "fontIds.h"

namespace {
constexpr int kCoverRadius = 18;
constexpr int kMenuRadius = 30;
constexpr int kBottomRadius = 15;
constexpr int kRowRadius = 20;
constexpr int kInteractiveInsetX = 20;
constexpr int kSelectableRowGap = 6;
constexpr int kTitleFontId = UI_12_FONT_ID;  // Requested main title size: 12px
constexpr int kGuideFontId = SMALL_FONT_ID;  // Closest available to requested 6px

#if HU_METALIO_MP3
RoundedRaffHomeAlignment::Span homeAlignment(const GfxRenderer& renderer, int contentWidth, int coverWidth) {
  const int expansion = RoundedRaffHomeAlignment::expansionForScale(renderer.uiScale());
  return RoundedRaffHomeAlignment::expandedCover(contentWidth, coverWidth,
                                                 RoundedRaffMetrics::values.contentSidePadding, expansion);
}
#else
// Keep the progress track aligned with the actual outer edges of the
// upper-row "Könyvtár" and "Böngésző" labels.
int roundedRaffHomeMenuInset(int contentWidth, int actualCoverWidth) {
  const int padding = RoundedRaffMetrics::values.contentSidePadding;
  const int coverInset = padding + (contentWidth - 2 * padding - actualCoverWidth) / 2;
  return std::max(72, coverInset);
}
#endif

void drawScrollBar(const GfxRenderer& renderer, Rect rect, int itemCount, int pageStartIndex, int pageItems) {
  if (itemCount <= 0 || pageItems <= 0 || itemCount <= pageItems) {
    return;
  }

  const int barW = RoundedRaffMetrics::values.scrollBarWidth;
  const int barX = rect.x + rect.width - RoundedRaffMetrics::values.scrollBarRightOffset - barW;
  const int barY = rect.y;
  const int barH = rect.height;

  const int thumbH = std::max(10, (barH * pageItems) / itemCount);
  const int maxStart = std::max(1, itemCount - pageItems);
  const int maxTravel = std::max(1, barH - thumbH);
  const int clampedStart = std::clamp(pageStartIndex, 0, maxStart);
  const int thumbY = barY + (clampedStart * maxTravel) / maxStart;

  renderer.fillRect(barX, thumbY, barW, thumbH);
}

}  // namespace
int coverWidth = 0;
#if HU_METALIO_MP3
namespace {
constexpr int kHomeCoverTop = 8;
constexpr int kHomeProgressGap = 20;
constexpr int kHomeMinProgressGap = 4;
// Geometry belongs to the same cached home cover as coverWidth.
int homeCoverDrawTop = kHomeCoverTop;
int homeCoverDrawHeight = RoundedRaffMetrics::values.homeCoverHeight;
}  // namespace
#endif

void RoundedRaffTheme::drawHeader(const GfxRenderer& renderer, Rect rect, const char* title, const char* subtitle,
                                  const bool backButton) const {
  const bool home = !backButton && rect.height ==
      RoundedRaffMetrics::values.homeTopPadding - RoundedRaffMetrics::values.topPadding;
  if (!home) { BaseTheme::drawHeader(renderer, rect, title, subtitle, backButton); return; }
  // Home-only: retain status chrome, center book title and author underneath.
  BaseTheme::drawHeader(renderer, rect, nullptr, nullptr, false);
  if (!title || !*title) return;
  const int width = rect.width - 2 * RoundedRaffMetrics::values.headerSidePadding;
  const std::string name = renderer.truncatedText(UI_12_FONT_ID, title, width, EpdFontFamily::BOLD);
  const int nameWidth = renderer.getTextWidth(UI_12_FONT_ID, name.c_str(), EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, rect.x + (rect.width - nameWidth) / 2, rect.y + 27,
                    name.c_str(), true, EpdFontFamily::BOLD);
  if (subtitle && *subtitle) {
    const std::string author = renderer.truncatedText(UI_12_FONT_ID, subtitle, width);
    const int authorWidth = renderer.getTextWidth(UI_12_FONT_ID, author.c_str());
    renderer.drawText(UI_12_FONT_ID, rect.x + (rect.width - authorWidth) / 2,
                      rect.y + 66, author.c_str(), true);
  }
}

void RoundedRaffTheme::drawRecentBookCover(GfxRenderer& renderer, Rect rect, const std::vector<RecentBook>& recentBooks,
                                           const int selectorIndex, bool& coverRendered, bool& coverBufferStored,
                                           bool& bufferRestored, std::function<bool()> storeCoverBuffer, int progressPercent) const {
  const int tileWidth = rect.width - 2 * RoundedRaffMetrics::values.contentSidePadding;
  const int tileHeight = rect.height;
  const int tileY = rect.y;
  const bool hasContinueReading = !recentBooks.empty();
  if (!coverRendered || !hasContinueReading)
    coverWidth = std::min(tileWidth, RoundedRaffMetrics::values.homeCoverHeight * 2 / 3);
  // Reserve the bottom of the tile for reading progress, not vertical cover centering.
  const int imgY = tileY + 8;
  const int tileX = rect.x + RoundedRaffMetrics::values.contentSidePadding;

  // Draw book card regardless, fill with message based on `hasContinueReading`
  // Draw cover image as background if available (inside the box)
  // Only load from SD on first render, then use stored buffer
  if (hasContinueReading) {
    RecentBook book = recentBooks[0];
    if (!coverRendered) {
      std::string coverPath = book.coverBmpPath;
      bool hasCover = true;
#if HU_METALIO_MP3
      homeCoverDrawTop = kHomeCoverTop;
      homeCoverDrawHeight = RoundedRaffMetrics::values.homeCoverHeight;
      int drawnWidth = coverWidth;
#endif
      if (coverPath.empty()) {
        hasCover = false;
      } else {
        const std::string coverBmpPath =
            UITheme::getCoverThumbPath(coverPath, RoundedRaffMetrics::values.homeCoverHeight);

        // First time: load cover from SD and render
        HalFile file;
        if (Storage.openFileForRead("HOME", coverBmpPath, file)) {
          Bitmap bitmap(file);
          if (bitmap.parseHeaders() == BmpReaderError::Ok) {
#if HU_METALIO_MP3
            // Borrow the unused vertical padding so a tall thumbnail stays
            // pixel-for-pixel, without moving the progress bar or menu.
            coverWidth = std::clamp(renderer.bitmapWidth(bitmap), 1, tileWidth);
            drawnWidth = coverWidth;
            const auto placement = RoundedRaffHomeAlignment::placeCover(
                renderer.bitmapWidth(bitmap), renderer.bitmapHeight(bitmap), tileWidth, kHomeCoverTop,
                kHomeCoverTop + RoundedRaffMetrics::values.homeCoverHeight + kHomeProgressGap,
                kHomeMinProgressGap);
            if (placement.width > 0 && placement.height > 0 &&
                renderer.drawBitmap(bitmap, tileX + (tileWidth - placement.width) / 2,
                                    tileY + placement.top, placement.width, placement.height)) {
              drawnWidth = placement.width;
              homeCoverDrawTop = placement.top;
              homeCoverDrawHeight = placement.height;
              renderer.maskRoundedRectOutsideCorners(tileX + (tileWidth - drawnWidth) / 2,
                                                     tileY + homeCoverDrawTop, drawnWidth,
                                                     homeCoverDrawHeight, kCoverRadius, Color::White);
            } else {
              hasCover = false;
            }
#else
            coverWidth = std::clamp(renderer.bitmapWidth(bitmap), 1, tileWidth);
            // Narrow covers come out taller than the slot; fill 1:1 and crop
            // vertically instead of rescaling the dither.
            drawCoverThumbFill(renderer, bitmap,
                               Rect{tileX + (tileWidth - coverWidth) / 2, imgY, coverWidth,
                                    RoundedRaffMetrics::values.homeCoverHeight});
            renderer.maskRoundedRectOutsideCorners(tileX + (tileWidth - coverWidth) / 2, imgY, coverWidth,
                                                   RoundedRaffMetrics::values.homeCoverHeight, kCoverRadius,
                                                   Color::White);
#endif
          } else {
            hasCover = false;
          }
          file.close();
        } else {
          hasCover = false;
        }
      }

      // Draw either way
#if HU_METALIO_MP3
      renderer.drawRoundedRect(tileX + (tileWidth - drawnWidth) / 2, tileY + homeCoverDrawTop, drawnWidth,
                               homeCoverDrawHeight, 1, kCoverRadius, true);
#else
      renderer.drawRoundedRect(tileX + (tileWidth - coverWidth) / 2, imgY, coverWidth,
                               RoundedRaffMetrics::values.homeCoverHeight, 1, kCoverRadius, true);
#endif

      if (!hasCover) {
        // Render empty cover
        renderer.fillRect(tileX + (tileWidth - coverWidth) / 2, imgY + (RoundedRaffMetrics::values.homeCoverHeight / 3),
                          coverWidth, 2 * RoundedRaffMetrics::values.homeCoverHeight / 3, true);
        renderer.drawIcon(CoverIcon, tileX + (tileWidth - coverWidth) / 2 + 24, imgY + 24, 32);
        renderer.maskRoundedRectOutsideCorners(tileX + (tileWidth - coverWidth) / 2, imgY, coverWidth,
                                               RoundedRaffMetrics::values.homeCoverHeight, kCoverRadius,
                                               Color::White);
      }

      coverBufferStored = storeCoverBuffer();
      coverRendered = coverBufferStored;  // Only consider it rendered if we successfully stored the buffer
    }

#if HU_METALIO_MP3
    const int coverY = tileY + homeCoverDrawTop;
    const int coverBottom = coverY + homeCoverDrawHeight;
    if (homeCoverDrawTop > 0) {
      renderer.fillRoundedRect(tileX, tileY, tileWidth, homeCoverDrawTop, kRowRadius,
                               true, true, false, false, Color::White);
    }
    renderer.fillRect(tileX, coverY, (tileWidth - coverWidth) / 2, homeCoverDrawHeight, false);
    renderer.fillRect(tileX + (tileWidth + coverWidth) / 2, coverY,
                      (tileWidth - coverWidth) / 2, homeCoverDrawHeight, false);
    renderer.fillRoundedRect(tileX, coverBottom, tileWidth, tileY + tileHeight - coverBottom, kRowRadius,
                             false, false, true, true, Color::White);
#else
    renderer.fillRoundedRect(tileX, tileY, tileWidth, imgY - tileY, kRowRadius, true, true, false, false,
                             Color::White);
    renderer.fillRect(tileX, imgY, (tileWidth - coverWidth) / 2, RoundedRaffMetrics::values.homeCoverHeight,
                            false);
    renderer.fillRect(tileX + (tileWidth + coverWidth) / 2, imgY, (tileWidth - coverWidth) / 2,
                            RoundedRaffMetrics::values.homeCoverHeight, false);
    renderer.fillRoundedRect(tileX, imgY + RoundedRaffMetrics::values.homeCoverHeight, tileWidth,
                             tileHeight - (imgY - tileY + RoundedRaffMetrics::values.homeCoverHeight), kRowRadius,
                             false, false, true, true, Color::White);
#endif

    // Book progress sits below the cover, separate from the cached cover image.
    // Unknown progress stays an empty track; it never triggers EPUB pagination.
#if HU_METALIO_MP3
    const auto alignment = homeAlignment(renderer, rect.width, coverWidth);
    const int progressX = rect.x + alignment.left;
    const int progressWidth = alignment.right - alignment.left;
#else
    const int progressInset = roundedRaffHomeMenuInset(rect.width, coverWidth);
    const int progressX = rect.x + progressInset;
    const int progressWidth = rect.width - 2 * progressInset;
#endif
#if HU_METALIO_MP3
    const int progressY = tileY + kHomeCoverTop + RoundedRaffMetrics::values.homeCoverHeight + kHomeProgressGap;
#else
    const int progressY = imgY + RoundedRaffMetrics::values.homeCoverHeight + 20;
#endif
    if (progressWidth > 0 && progressY + 8 < tileY + tileHeight) {
      renderer.fillRect(progressX, progressY, progressWidth, 6, false);
      renderer.drawRect(progressX, progressY, progressWidth, 6);
      if (progressPercent >= 0) {
        renderer.fillRect(progressX + 1, progressY + 1,
                          (progressWidth - 2) * std::clamp(progressPercent, 0, 100) / 100, 4, true);
      }
    }
  } else {
    renderer.fillRoundedRect(tileX, tileY, tileWidth, tileHeight, kRowRadius, Color::White);
    renderer.drawCenteredText(kTitleFontId, rect.y + rect.height / 2 - renderer.getLineHeight(kTitleFontId) / 2,
                              tr(STR_NO_OPEN_BOOK));
  }
}

int RoundedRaffTheme::getMenuRowHeight(const GfxRenderer& renderer) const {
  return renderer.getLineHeight(kTitleFontId) + 20;  // 10px top + 10px bottom
}

#if HU_METALIO_MP3
int RoundedRaffTheme::homeMenuCellHeight(const GfxRenderer& renderer) {
  return std::max(44, renderer.getLineHeight(kTitleFontId) + 28);
}

int RoundedRaffTheme::homeMenuRowOffset(const GfxRenderer& renderer, int row) {
  // Start with the 069 row positions, then apply physical-pixel adjustments.
  const float scale = renderer.uiScale();
  const int span = homeMenuCellHeight(renderer) - 4 + static_cast<int>(std::lround(10.0f / scale));
  const int shiftPx = row == 0 ? -40 : row == 1 ? -10 : 20;
  return row * span / 2 + static_cast<int>(std::lround(shiftPx / scale));
}
#endif

void RoundedRaffTheme::drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                                      const std::function<std::string(int index)>& buttonLabel,
                                      const std::function<UIIcon(int index)>& rowIcon) const {
  (void)rowIcon;
  // RoundedRaff Home: edge-aligned two-column labels.
  // Selection is navigable but has no visual highlight.
#if HU_METALIO_MP3
  constexpr int homeButtons = 6;
#else
  constexpr int homeButtons = 4;
#endif
  if (buttonCount == homeButtons &&
      rect.y == RoundedRaffMetrics::values.homeTopPadding +
                    RoundedRaffMetrics::values.homeCoverTileHeight +
                    RoundedRaffMetrics::values.homeMenuTopOffset) {
    // Align the labels with the same expanded cover span as the progress bar.
#if HU_METALIO_MP3
    const auto alignment = homeAlignment(renderer, rect.width, coverWidth);
    const int leftInset = alignment.left;
    const int rightEdge = alignment.right;
#else
    const int leftInset = roundedRaffHomeMenuInset(rect.width, coverWidth);
    const int rightEdge = rect.width - leftInset;
#endif
#if !HU_METALIO_MP3
    constexpr int rowGap = 16;
#endif
    // The full half-width is available to each edge-aligned menu label.
    // Avoid truncating 'Beállítások' merely because the pill-button padding
    // from the previous layout was still being subtracted.
    const int maxLabelWidth = std::max(1, std::min(rect.width / 2 - leftInset, rightEdge - rect.width / 2) - 4);
    const int rowHeight = std::max(44, getMenuRowHeight(renderer) + 8);
    for (int i = 0; i < homeButtons; ++i) {
      const std::string label = buttonLabel(i);
      const int labelFont = renderer.getTextWidth(kTitleFontId, label.c_str(), EpdFontFamily::BOLD)
                               <= maxLabelWidth ? kTitleFontId : UI_10_FONT_ID;
      const std::string line =
          renderer.truncatedText(labelFont, label.c_str(), maxLabelWidth, EpdFontFamily::BOLD);
      const int textWidth = renderer.getTextWidth(labelFont, line.c_str(), EpdFontFamily::BOLD);
      const int fontHeight = renderer.getLineHeight(labelFont);
      const bool right = (i % 2) == 1;
      const int textX = right
          ? rect.x + rightEdge - textWidth
          : rect.x + leftInset;
#if HU_METALIO_MP3
      const int y = rect.y + homeMenuRowOffset(renderer, i / 2);
#else
      // Keep the original two-row layout on other targets.
      const int y = rect.y + (i / 2) * (rowHeight + rowGap - 20);
#endif
      const int textY = y + (rowHeight - fontHeight) / 2;
      renderer.drawText(labelFont, textX, textY, line.c_str(), true,
                        EpdFontFamily::BOLD);
    }
    return;
  }
  const int sidePadding = RoundedRaffMetrics::values.contentSidePadding;
  const int rowX = rect.x + sidePadding;
  const int rowHeight = getMenuRowHeight(renderer);  // shared with HomeActivity's touch grid
  const int rowGap = kSelectableRowGap;
  const int rowStep = rowHeight + rowGap;
  const int pageItems = std::max(1, rect.height / rowStep);
  const int safeSelectedIndex = std::max(0, selectedIndex);
  const int pageStartIndex = (safeSelectedIndex / pageItems) * pageItems;
  const int menuTop = rect.y;
  const int textLineHeight = renderer.getLineHeight(kTitleFontId);
  const int menuMaxWidth = std::max(0, rect.width - sidePadding * 2);

  for (int i = pageStartIndex; i < buttonCount && i < pageStartIndex + pageItems; ++i) {
    const std::string label = buttonLabel(i);
    const int rowY = menuTop + (i - pageStartIndex) * rowStep;
    constexpr int kRowPaddingX = 40;  // 20px L/R
    const int maxLabelWidth = std::max(0, menuMaxWidth - kRowPaddingX);
    const std::string truncatedLabel =
        renderer.truncatedText(kTitleFontId, label.c_str(), maxLabelWidth, EpdFontFamily::BOLD);
    const int rowWidth = std::min(
        menuMaxWidth, renderer.getTextWidth(kTitleFontId, truncatedLabel.c_str(), EpdFontFamily::BOLD) + kRowPaddingX);
    const bool isSelected = selectedIndex == i;
    renderer.fillRoundedRect(rowX, rowY, rowWidth, rowHeight, kMenuRadius, isSelected ? Color::Black : Color::White);
    const int textY = rowY + (rowHeight - textLineHeight) / 2;
    const int textX = rowX + kInteractiveInsetX;
    if (selectedIndex == i) {
      renderer.drawText(kTitleFontId, textX, textY, truncatedLabel.c_str(), false, EpdFontFamily::BOLD);
    } else {
      renderer.drawText(kTitleFontId, textX, textY, truncatedLabel.c_str(), true, EpdFontFamily::BOLD);
    }
  }

  drawScrollBar(renderer, rect, buttonCount, pageStartIndex, pageItems);
}

void RoundedRaffTheme::drawTextField(const GfxRenderer& renderer, Rect rect, const int textWidth, bool cursorMode,
                                     int contentStartX, int contentWidth) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int lineY = rect.y + rect.height + lineHeight + metrics.verticalSpacing;
  const int thickness = cursorMode ? 3 : 2;

  if (contentWidth > 0) {
    renderer.drawLine(rect.x + contentStartX, lineY, rect.x + contentStartX + contentWidth - 1, lineY, thickness, true);
    return;
  }

  constexpr int hPadding = 8;
  const int lineW = textWidth + hPadding * 2;
  const int lineStart = rect.x + (rect.width - lineW) / 2;
  renderer.drawLine(lineStart, lineY, lineStart + lineW - 1, lineY, thickness, true);
}

void RoundedRaffTheme::drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                                       const char* btn4) const {
  if (gpio.hasTouch()) {
    return;
  }

  const GfxRenderer::Orientation origOrientation = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  const int sidePadding = 20;
  const int groupGap = 10;
  const int bottomMargin = 10;
  const int hintHeight = RoundedRaffMetrics::values.buttonHintsHeight - 10;  // 30px total guide height
  const int groupWidth = (pageWidth - sidePadding * 2 - groupGap) / 2;
  const int hintY = pageHeight - hintHeight - bottomMargin;
  const int textY = hintY + (hintHeight - renderer.getLineHeight(kGuideFontId)) / 2;

  if (renderer.getRenderMode() != GfxRenderer::BW && !renderer.grayPlanesAreAbsolute()) {
    renderer.fillRect(sidePadding, hintY, groupWidth, hintHeight, true);
    renderer.fillRect(sidePadding + groupWidth + groupGap, hintY, groupWidth, hintHeight, true);
    renderer.setOrientation(origOrientation);
    return;
  }

  const bool backDisabled = (btn1 == nullptr || btn1[0] == '\0');
  const int leftGroupX = sidePadding;
  const int rightGroupX = leftGroupX + groupWidth + groupGap;
  const std::string backLabel = backDisabled ? "" : std::string(btn1);
  // Callers should provide the button labels. If a label is not specified, it should render empty.
  const std::string selectText = (btn2 && btn2[0] != '\0') ? std::string(btn2) : "";
  const std::string upText = (btn3 && btn3[0] != '\0') ? std::string(btn3) : "";
  const std::string downText = (btn4 && btn4[0] != '\0') ? std::string(btn4) : "";

  // Ensure button hints always "win" visually even if other elements accidentally render into this area.
  renderer.fillRect(leftGroupX, hintY, groupWidth, hintHeight, false);
  renderer.fillRect(rightGroupX, hintY, groupWidth, hintHeight, false);

  renderer.drawRoundedRect(leftGroupX, hintY, groupWidth, hintHeight, 2, kBottomRadius, true);
  const int selectWidth = renderer.getTextWidth(kGuideFontId, selectText.c_str(), EpdFontFamily::REGULAR);
  const int downWidth = renderer.getTextWidth(kGuideFontId, downText.c_str(), EpdFontFamily::REGULAR);
  constexpr int innerEdgePadding = 16;

  const int backX = leftGroupX + innerEdgePadding;
  const int selectX = leftGroupX + groupWidth - innerEdgePadding - selectWidth;
  const int upX = rightGroupX + innerEdgePadding;
  const int downX = rightGroupX + groupWidth - innerEdgePadding - downWidth;

  if (!backDisabled) {
    renderer.drawText(kGuideFontId, backX, textY, backLabel.c_str(), true, EpdFontFamily::REGULAR);
  }
  renderer.drawText(kGuideFontId, selectX, textY, selectText.c_str(), true, EpdFontFamily::REGULAR);

  renderer.drawRoundedRect(rightGroupX, hintY, groupWidth, hintHeight, 2, kBottomRadius, true);

  renderer.drawText(kGuideFontId, upX, textY, upText.c_str(), true, EpdFontFamily::REGULAR);
  renderer.drawText(kGuideFontId, downX, textY, downText.c_str(), true, EpdFontFamily::REGULAR);

  renderer.setOrientation(origOrientation);
}
