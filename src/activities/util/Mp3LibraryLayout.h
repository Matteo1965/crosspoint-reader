#pragma once

#include <FreeInkApp.h>

namespace Mp3LibraryLayout {
inline constexpr int PAGE_SIZE = 6;
inline constexpr int BROWSE_COLUMN = 0;
inline constexpr int RESUME_COLUMN = 1;
inline constexpr int16_t FOOTER_LIFT = 12;
inline constexpr int16_t FOOTER_EXTRA_HEIGHT = 8;
inline constexpr int16_t FOOTER_NAV_GAP = 16;
inline constexpr freeink::ui::ActionId RESUME_ACTION = 2;
inline constexpr freeink::ui::ActionId BROWSE_ACTION = 3;
inline freeink::ui::Rect column(freeink::ui::Rect band, int index, int columns) {
  const int left = band.x + band.width * index / columns;
  const int right = band.x + band.width * (index + 1) / columns;
  return {static_cast<int16_t>(left), band.y, static_cast<int16_t>(right - left), band.height};
}
template <size_t MaxInteractions>
freeink::ui::Rect reserveFooter(freeink::ui::Screen<MaxInteractions>& screen, int16_t controlHeight) {
  screen.takeBottom(FOOTER_LIFT);
  return screen.takeBottom(controlHeight + FOOTER_EXTRA_HEIGHT, FOOTER_NAV_GAP);
}

template <size_t MaxInteractions>
void footerButtons(freeink::ui::Screen<MaxInteractions>& screen, freeink::ui::Rect band,
                   const char* browseLabel, const char* resumeLabel, bool canResume) {
  namespace fui = freeink::ui;
  fui::ButtonProps button;
  button.text = screen.theme().bodyText;
  button.text.bold = true;
  button.text.maxLines = 1;
  button.styles = fui::plainStyles(fui::Paint::solid(fui::Color::Black));
  button.styles.disabled.foreground = fui::Paint::solid(fui::Color::DarkGray);
  button.padding = {};
  // Retain the former lower touch area without expanding toward navigation.
  button.hitPadding.bottom = FOOTER_LIFT;
  button.label = browseLabel;
  button.action = BROWSE_ACTION;
  screen.button(button, column(band, BROWSE_COLUMN, 2));
  button.label = resumeLabel;
  button.action = RESUME_ACTION;
  button.enabled = canResume;
  screen.button(button, column(band, RESUME_COLUMN, 2));
}
inline freeink::ui::Rect cell(freeink::ui::Rect body, int index, int gap) {
  const int columns = body.width > body.height ? 3 : 2;
  const int rows = PAGE_SIZE / columns;
  const int width = (body.width - (columns - 1) * gap) / columns;
  const int height = (body.height - (rows - 1) * gap) / rows;
  return {static_cast<int16_t>(body.x + (index % columns) * (width + gap)),
          static_cast<int16_t>(body.y + (index / columns) * (height + gap)),
          static_cast<int16_t>(width), static_cast<int16_t>(height)};
}
}
