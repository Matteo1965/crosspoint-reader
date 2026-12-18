#if HU_METALIO_MP3
#include "Mp3PlayerActivity.h"

#include <I18n.h>

#include <cstdio>
#include <utility>

#include "components/CatalogScreens.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId PLAY_PAUSE = 1;
constexpr fui::ActionId VOLUME = 2;
constexpr uint32_t UPDATE_MS = 15000;
}  // namespace

Mp3PlayerActivity::Mp3PlayerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string filePath)
    : Activity("Mp3Player", renderer, mappedInput),
      UiAppHost(renderer),
      path(std::move(filePath)),
      title(path.substr(path.find_last_of('/') + 1)) {}

void Mp3PlayerActivity::onEnter() {
  Activity::onEnter();
  ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  resetUi();
  app.on(PLAY_PAUSE, &Mp3PlayerActivity::primaryEvent, this);
  app.on(VOLUME, &Mp3PlayerActivity::volumeEvent, this);
  app.setScreen(&Mp3PlayerActivity::screenEntry, this);
  player.start(path);
  previousState = player.state();
  previousUpdate = millis();
  requestUpdate();
}

void Mp3PlayerActivity::onExit() {
  closeRouting();
  player.stop();
  Activity::onExit();
}

void Mp3PlayerActivity::prepareForSleep() { player.stop(); }

void Mp3PlayerActivity::primary() {
  if (player.state() == MetalioMp3Player::State::Starting) return;
  if (player.state() == MetalioMp3Player::State::Playing) {
    player.togglePause();
  } else {
    player.start(path);
  }
  requestUpdate();
}

void Mp3PlayerActivity::changeVolume(int delta) {
  player.changeVolume(delta);
  requestUpdate();
}

void Mp3PlayerActivity::primaryEvent(const fui::ActionEvent&, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->primary();
}

void Mp3PlayerActivity::volumeEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->changeVolume(event.value);
}

void Mp3PlayerActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    finish();
    return;
  }
  const auto route = routeTouch(mappedInput);
  if (route.routed && app.invalidated()) requestUpdate();
  if (route) return;
  if (ignoreConfirmRelease) {
    if (!mappedInput.isPressed(Button::Confirm)) ignoreConfirmRelease = false;
  } else if (mappedInput.wasReleased(Button::Confirm)) {
    primary();
  }
  if (mappedInput.wasReleased(Button::Left) || mappedInput.wasReleased(Button::Up)) changeVolume(-5);
  if (mappedInput.wasReleased(Button::Right) || mappedInput.wasReleased(Button::Down)) changeVolume(5);
  const auto current = player.state();
  if (previousState != current || (current == MetalioMp3Player::State::Playing && !player.isPaused() &&
                                  millis() - previousUpdate >= UPDATE_MS)) {
    previousState = current;
    previousUpdate = millis();
    requestUpdate();
  }
}

void Mp3PlayerActivity::screenEntry(UiScreen& screen, void* context) {
  static_cast<Mp3PlayerActivity*>(context)->buildScreen(screen);
}

void Mp3PlayerActivity::buildScreen(UiScreen& screen) {
  catalogScreenHeader(screen, renderer, tr(STR_MP3_PLAYER));
  const auto& theme = screen.theme();
  const auto state = player.state();
  const char* statusLabel = tr(STR_MP3_READY);
  const char* primaryLabel = tr(STR_MP3_PLAY);
  switch (state) {
    case MetalioMp3Player::State::Idle:
      break;
    case MetalioMp3Player::State::Starting:
      statusLabel = tr(STR_LOADING);
      primaryLabel = tr(STR_LOADING_POPUP);
      break;
    case MetalioMp3Player::State::Playing:
      statusLabel = player.isPaused() ? tr(STR_MP3_PAUSED) : tr(STR_MP3_PLAYING);
      primaryLabel = player.isPaused() ? tr(STR_MP3_PLAY) : tr(STR_MP3_PAUSE);
      break;
    case MetalioMp3Player::State::Finished:
      statusLabel = tr(STR_MP3_FINISHED);
      break;
    case MetalioMp3Player::State::Failed:
      statusLabel = tr(STR_MP3_FAILED);
      break;
  }
  auto style = theme.bodyText;
  style.align = fui::TextAlign::Center;
  style.maxLines = 2;
  const int16_t line = screen.target().lineHeight(style.font);
  screen.insetContent(fui::Insets{theme.spaceMd, theme.spaceLg, 0, theme.spaceLg});
  screen.target().text(screen.takeTop(line * 2, theme.spaceMd), title.c_str(), style);
  screen.target().text(screen.takeTop(line * 2, theme.spaceMd), statusLabel, style);
  const uint32_t sec = player.elapsedSeconds();
  char time[32];
  snprintf(time, sizeof(time), "%02lu:%02lu:%02lu", static_cast<unsigned long>(sec / 3600),
           static_cast<unsigned long>((sec / 60) % 60), static_cast<unsigned long>(sec % 60));
  screen.target().text(screen.takeTop(line, theme.spaceMd), time, style);
  screen.button(primaryLabel, PLAY_PAUSE, 0,
                state == MetalioMp3Player::State::Starting ? fui::StateDisabled : fui::StateNormal);

  char volumeText[64];
  snprintf(volumeText, sizeof(volumeText), "%s: %u%%", tr(STR_MP3_VOLUME), static_cast<unsigned>(player.volume()));
  screen.target().text(screen.takeTop(line, theme.spaceSm), volumeText, style);
  const auto band = screen.takeTop(theme.rowHeight, theme.spaceSm);
  const int16_t half = (band.width - theme.spaceSm) / 2;
  volumeButton.label = "-";
  volumeButton.action = VOLUME;
  volumeButton.value = -5;
  screen.button(volumeButton, fui::Rect{band.x, band.y, half, band.height});
  volumeButton.label = "+";
  volumeButton.value = 5;
  screen.button(volumeButton, fui::Rect{static_cast<int16_t>(band.x + half + theme.spaceSm), band.y, half, band.height});
}

void Mp3PlayerActivity::render(RenderLock&&) {
  renderer.clearScreen();
  renderUi();
  const auto state = player.state();
  const char* primaryLabel = state == MetalioMp3Player::State::Starting ? "" :
      (state == MetalioMp3Player::State::Playing && !player.isPaused() ? tr(STR_MP3_PAUSE) : tr(STR_MP3_PLAY));
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), primaryLabel, "-", "+");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
#endif
