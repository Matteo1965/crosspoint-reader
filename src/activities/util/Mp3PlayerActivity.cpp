#if HU_METALIO_MP3
#include "Mp3PlayerActivity.h"

#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <utility>

#include "audio/Mp3PlaybackStore.h"
#include "components/CatalogScreens.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId PLAY_PAUSE = 1;
constexpr fui::ActionId VOLUME = 2;
constexpr fui::ActionId SEEK = 3;
constexpr uint32_t UPDATE_MS = 15000;
constexpr uint32_t SAVE_MS = 60000;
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
  app.on(SEEK, &Mp3PlayerActivity::seekEvent, this);
  app.setScreen(&Mp3PlayerActivity::screenEntry, this);
  player.setVolume(Mp3PlaybackStore::loadVolume());
  savedPosition = Mp3PlaybackStore::loadPosition(path);
  startTrack(savedPosition);
  requestUpdate();
}

void Mp3PlayerActivity::onExit() {
  closeRouting();
  stopAndSave();
  Activity::onExit();
}

void Mp3PlayerActivity::prepareForSleep() { stopAndSave(); }

void Mp3PlayerActivity::startTrack(uint32_t position, bool paused) {
  playbackObserved = false;
  handledFinish = false;
  previousSave = previousUpdate = millis();
  player.start(path, position, paused);
  previousState = player.state();
}

void Mp3PlayerActivity::checkpoint(bool force) {
  const auto state = player.state();
  if (state == MetalioMp3Player::State::Playing) playbackObserved = true;
  if (state == MetalioMp3Player::State::Finished) {
    if (!force) return;
    if (savedPosition != 0 && Mp3PlaybackStore::savePosition(path, 0)) savedPosition = 0;
    return;
  }
  if (!playbackObserved || (!force && millis() - previousSave < SAVE_MS)) return;
  previousSave = millis();
  const uint32_t pos = player.elapsedSeconds();
  if (pos != savedPosition && Mp3PlaybackStore::savePosition(path, pos)) savedPosition = pos;
}

void Mp3PlayerActivity::stopAndSave() {
  const auto state = player.state();
  // Save only a real played position, not a pending seek that has not opened.
  if (state == MetalioMp3Player::State::Playing) playbackObserved = true;
  player.stop();
  if (state == MetalioMp3Player::State::Finished) {
    if (savedPosition != 0) Mp3PlaybackStore::savePosition(path, 0);
  } else if (playbackObserved && player.elapsedSeconds() != savedPosition) {
    Mp3PlaybackStore::savePosition(path, player.elapsedSeconds());
  }
  playbackObserved = false;
}

void Mp3PlayerActivity::seekBy(int delta) {
  if (player.state() != MetalioMp3Player::State::Playing || !player.durationSeconds()) return;
  const auto target = std::clamp<int64_t>(static_cast<int64_t>(player.elapsedSeconds()) + delta, 0,
                                         player.durationSeconds() - 1);
  if (target == player.elapsedSeconds()) return;
  const bool paused = player.isPaused();
  checkpoint(true);
  startTrack(static_cast<uint32_t>(target), paused);
  requestUpdate();
}

void Mp3PlayerActivity::advance() {
  handledFinish = true;
  checkpoint(true);
  std::string next = Mp3PlaybackStore::nextTrack(path);
  if (next.empty()) return;
  player.stop();
  {
    RenderLock lock;
    path = std::move(next);
    title = path.substr(path.find_last_of('/') + 1);
  }
  savedPosition = Mp3PlaybackStore::loadPosition(path);
  // Sequential listening starts the next chapter at its beginning, not an
  // unrelated older bookmark. Manual opening restores its checkpoint.
  startTrack(0);
  requestUpdate();
}

void Mp3PlayerActivity::primary() {
  if (player.state() == MetalioMp3Player::State::Starting) return;
  if (player.state() == MetalioMp3Player::State::Playing) {
    player.togglePause();
    if (player.isPaused()) checkpoint(true);
  } else {
    startTrack(player.state() == MetalioMp3Player::State::Finished ? 0 : savedPosition);
  }
  requestUpdate();
}

void Mp3PlayerActivity::changeVolume(int delta) {
  const auto prior = player.volume();
  player.changeVolume(delta);
  if (player.volume() != prior) Mp3PlaybackStore::saveVolume(player.volume());
  requestUpdate();
}

void Mp3PlayerActivity::primaryEvent(const fui::ActionEvent&, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->primary();
}

void Mp3PlayerActivity::seekEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->seekBy(event.value);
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
  if (current == MetalioMp3Player::State::Finished && !handledFinish) {
    advance();
    requestUpdate();
    return;
  }
  checkpoint();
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
      statusLabel = player.durationSeconds() ? tr(STR_LOADING) : tr(STR_INDEXING);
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
  const uint32_t total = player.durationSeconds();
  char time[64], elapsed[24], duration[24];
  const auto format = [](char* out, size_t n, uint32_t seconds) {
    snprintf(out, n, "%02lu:%02lu:%02lu", static_cast<unsigned long>(seconds / 3600),
             static_cast<unsigned long>((seconds / 60) % 60), static_cast<unsigned long>(seconds % 60));
  };
  format(elapsed, sizeof(elapsed), sec);
  if (total) format(duration, sizeof(duration), total);
  else snprintf(duration, sizeof(duration), "--:--:--");
  snprintf(time, sizeof(time), "%s / %s", elapsed, duration);
  screen.target().text(screen.takeTop(line, theme.spaceMd), time, style);
  fui::ProgressBarProps progress;
  progress.value = static_cast<int32_t>(sec);
  progress.max = static_cast<int32_t>(total);
  progress.border = fui::Paint::solid(fui::Color::Black);
  progress.borderWidth = 1;
  fui::progressBar(screen.frame(), screen.takeTop(12, theme.spaceMd), progress);
  screen.button(primaryLabel, PLAY_PAUSE, 0,
                state == MetalioMp3Player::State::Starting ? fui::StateDisabled : fui::StateNormal);

  const auto seekBand = screen.takeTop(theme.rowHeight, theme.spaceMd);
  const int16_t seekHalf = (seekBand.width - theme.spaceSm) / 2;
  fui::ButtonProps seekButton;
  seekButton.label = "-30 s";
  seekButton.action = SEEK;
  seekButton.value = -30;
  seekButton.enabled = state == MetalioMp3Player::State::Playing;
  screen.button(seekButton, fui::Rect{seekBand.x, seekBand.y, seekHalf, seekBand.height});
  seekButton.label = "+30 s";
  seekButton.value = 30;
  screen.button(seekButton, fui::Rect{static_cast<int16_t>(seekBand.x + seekHalf + theme.spaceSm),
                                     seekBand.y, seekHalf, seekBand.height});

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
