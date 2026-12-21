#if HU_METALIO_MP3
#include "Mp3PlayerActivity.h"

#include "Mp3PlayerIcons.h"
#include "Mp3PlayerLayout.h"

#include <Bitmap.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "audio/Mp3PlaybackStore.h"
#include "components/CatalogScreens.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;
namespace mp3Icons = Mp3PlayerIcons;
namespace {
constexpr fui::ActionId PLAY_PAUSE = 1;
constexpr fui::ActionId VOLUME = 2;
constexpr fui::ActionId NAVIGATE = 3;
constexpr fui::ActionId BLUETOOTH = 4;
constexpr fui::ActionId TIMER = 5;
constexpr fui::ActionId CHAPTER = 6;
constexpr int CHAPTER_OPEN = -1;
constexpr int CHAPTER_PREV = -2;
constexpr int CHAPTER_NEXT = -3;
constexpr int BT_OPEN = -1;
constexpr int BT_SPEAKER = -2;
constexpr int BT_SCAN = -3;
constexpr int BT_PREV = -4;
constexpr int BT_NEXT = -5;
constexpr int BT_USE = -6;
constexpr size_t BT_PAGE_SIZE = 3;
constexpr uint32_t UPDATE_MS = 15000;
constexpr uint32_t SAVE_MS = 60000;
}  // namespace

Mp3PlayerActivity::Mp3PlayerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string filePath,
                                     bool resumePaused, bool preferBluetooth)
    : Activity("Mp3Player", renderer, mappedInput),
      UiAppHost(renderer),
      path(std::move(filePath)),
      title(path.substr(path.find_last_of('/') + 1)),
      resumePaused(resumePaused), preferBluetooth(preferBluetooth) {}

void Mp3PlayerActivity::onEnter() {
  Activity::onEnter();
  ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  resetUi();
  app.on(PLAY_PAUSE, &Mp3PlayerActivity::primaryEvent, this);
  app.on(VOLUME, &Mp3PlayerActivity::volumeEvent, this);
  app.on(NAVIGATE, &Mp3PlayerActivity::navigateEvent, this);
  app.on(TIMER, &Mp3PlayerActivity::timerEvent, this);
  app.on(BLUETOOTH, &Mp3PlayerActivity::bluetoothEvent, this);
  app.on(CHAPTER, &Mp3PlayerActivity::chapterEvent, this);
  app.setScreen(&Mp3PlayerActivity::screenEntry, this);
  player.setVolume(Mp3PlaybackStore::loadVolume());
  savedPosition = Mp3PlaybackStore::loadPosition(path);
  {
    RenderLock lock;
    artwork.load(path);
  }
  startTrack(savedPosition, resumePaused);
  Mp3PlaybackStore::saveLastTrack(path, player.state() != MetalioMp3Player::State::Failed, preferBluetooth);
  requestUpdate();
}

void Mp3PlayerActivity::onExit() {
  closeRouting();
  stopAndSave();
  if (!sleeping) Mp3PlaybackStore::saveLastTrack(path, false, preferBluetooth);
  bluetooth.end();
  artwork.clear();
  Activity::onExit();
}

void Mp3PlayerActivity::prepareForSleep() {
  if (sleeping) return;
  sleeping = true;
  const bool finished = timerExpired && player.state() == MetalioMp3Player::State::Finished;
  stopAndSave();
  if (timerExpired) {
    // At EOF resume at the next chapter, without starting a decoder before sleep.
    const auto next = finished ? Mp3PlaybackStore::nextTrack(path) : std::string{};
    const bool savedNext = !next.empty() && Mp3PlaybackStore::savePosition(next, 0) &&
                           Mp3PlaybackStore::saveLastTrack(next, true, preferBluetooth);
    if (!next.empty() && !savedNext) LOG_ERR("MP3", "Cannot save next chapter for wake");
    if (!savedNext && !Mp3PlaybackStore::saveLastTrack(path, true, preferBluetooth)) {
      LOG_ERR("MP3", "Cannot save audiobook for wake");
    }
    sleepTimer.clear();
  }
  bluetooth.end();
  bluetoothOutput = bluetoothPanel = false;
  artwork.clear();
}

void Mp3PlayerActivity::startTrack(uint32_t position, bool paused) {
  playbackObserved = false;
  handledFinish = false;
  previousSave = previousUpdate = millis();
  // A remembered Bluetooth route must never fall back to audible speaker
  // playback, including retries or adjacent tracks after a failed decoder.
  player.start(path, position, paused || (preferBluetooth && !bluetoothOutput), bluetoothOutput);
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
    if (savedPosition != 0 && Mp3PlaybackStore::savePosition(path, 0)) savedPosition = 0;
  } else if (playbackObserved && player.elapsedSeconds() != savedPosition) {
    const auto position = player.elapsedSeconds();
    if (Mp3PlaybackStore::savePosition(path, position)) savedPosition = position;
    else if (timerExpired) LOG_ERR("MP3", "Cannot save sleep timer playback position");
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
  auto next = Mp3PlaybackStore::nextTrack(path);
  if (!next.empty()) switchTrack(std::move(next), false);
}

void Mp3PlayerActivity::changeTrack(int direction) {
  const auto state = player.state();
  if (state == MetalioMp3Player::State::Starting) return;
  auto next = direction < 0 ? Mp3PlaybackStore::previousTrack(path) : Mp3PlaybackStore::nextTrack(path);
  if (!next.empty()) switchTrack(std::move(next), state == MetalioMp3Player::State::Playing && player.isPaused());
}

void Mp3PlayerActivity::switchTrack(std::string next, bool paused) {
  stopAndSave();
  {
    RenderLock lock;
    closeRouting();
    if (chapterPanel) {
      mappedInput.discardBufferedTouch();
      ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
    }
    chapterPanel = false;
    chapters = {};
    path = std::move(next);
    title = path.substr(path.find_last_of('/') + 1);
    artwork.load(path);
    nativeCoverShown = false;
  }
  savedPosition = Mp3PlaybackStore::loadPosition(path);
  // Chapter navigation begins at the start; opening from the browser resumes.
  // An explicit chapter change resets any older checkpoint for that track,
  // even if sleep occurs during indexing before playback can be observed.
  if (savedPosition != 0 && Mp3PlaybackStore::savePosition(path, 0)) savedPosition = 0;
  startTrack(0, paused);
  Mp3PlaybackStore::saveLastTrack(path, player.state() != MetalioMp3Player::State::Failed, preferBluetooth);
  requestUpdate();
}

void Mp3PlayerActivity::primary() {
  if (player.state() == MetalioMp3Player::State::Starting) return;
  if (preferBluetooth && !bluetoothOutput && !bluetoothPanel) {
    openBluetooth();
    return;
  }
  if (player.state() == MetalioMp3Player::State::Playing) {
    player.togglePause();
    if (player.isPaused()) checkpoint(true);
  } else {
    const auto position = player.state() == MetalioMp3Player::State::Finished ? 0 :
                          playbackObserved ? player.elapsedSeconds() : savedPosition;
    checkpoint(true);
    startTrack(position);
  }
  requestUpdate();
}

void Mp3PlayerActivity::changeVolume(int delta) {
  if (bluetoothOutput) return;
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

void Mp3PlayerActivity::navigateEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  if (event.value == -1 || event.value == 1) {
    self->changeTrack(event.value);
    self->requestUpdate();
  } else if (event.value == -30 || event.value == 30) {
    self->seekBy(event.value);
  }
}

void Mp3PlayerActivity::timerEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->timerAction(event.value);
}

void Mp3PlayerActivity::volumeEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->changeVolume(event.value);
}

void Mp3PlayerActivity::saveForOutputChange() {
  const auto state = player.state();
  outputPaused = player.isPaused() || !player.active();
  stopAndSave();  // joins both workers before the activity takes UART
  outputPosition = state == MetalioMp3Player::State::Finished ? 0 : player.elapsedSeconds();
}

void Mp3PlayerActivity::openBluetooth() {
  if (bluetoothOutput) {
    useSpeaker();
    return;
  }
  saveForOutputChange();
  preferBluetooth = true;
  Mp3PlaybackStore::saveLastTrack(path, true, true);
  {
    RenderLock lock;
    closeRouting();
    bluetoothPanel = true;
    bluetoothPage = 0;
    bluetooth.scan();
    nativeCoverShown = false;
  }
  requestUpdate();
}

void Mp3PlayerActivity::useSpeaker() {
  if (!bluetoothPanel) saveForOutputChange();
  {
    RenderLock lock;
    closeRouting();
    bluetooth.end();
    bluetoothPanel = false;
    bluetoothOutput = false;
    nativeCoverShown = false;
  }
  preferBluetooth = false;
  Mp3PlaybackStore::saveLastTrack(path, true, false);
  startTrack(outputPosition, outputPaused);
  requestUpdate();
}

void Mp3PlayerActivity::resumeBluetooth() {
  {
    RenderLock lock;
    closeRouting();
    bluetoothOutput = true;
    bluetoothPanel = false;
    nativeCoverShown = false;
  }
  startTrack(outputPosition, outputPaused);
  requestUpdate();
}

void Mp3PlayerActivity::pollBluetooth() {
  if (bluetooth.state() == HalMetalioBluetooth::State::Off) return;
  bool changed;
  {
    RenderLock lock;
    changed = bluetooth.poll();
  }
  using BtState = HalMetalioBluetooth::State;
  if (changed && bluetoothPanel && bluetooth.state() == BtState::Connected) {
    resumeBluetooth();
  } else if (changed && bluetoothOutput && bluetooth.state() == BtState::Lost) {
    saveForOutputChange();
    outputPaused = true;  // never reroute private audio to the speaker automatically
    {
      RenderLock lock;
      closeRouting();
      bluetoothOutput = false;
      if (chapterPanel || timerPanel) mappedInput.discardBufferedTouch();
      chapterPanel = false;
      timerPanel = false;
      chapters = {};
      bluetoothPanel = true;
      bluetoothPage = 0;
      nativeCoverShown = false;
    }
  }
  if (changed) requestUpdate();
  uint8_t code;
  while (bluetoothOutput && bluetooth.takeRemoteCode(code)) handleBluetoothRemote(code);
}

void Mp3PlayerActivity::handleBluetoothRemote(uint8_t code) {
  using Key = HalMetalioBluetooth::RemoteKey;
  // Play and pause are distinct commands, never a toggle.
  switch (static_cast<Key>(code)) {
    case Key::Play:
      if (!player.active()) {
        primary();
      } else if (player.isPaused()) {
        player.setPaused(false);
        requestUpdate();
      }
      break;
    case Key::Pause:
      if (player.active() && !player.isPaused()) {
        player.setPaused(true);
        checkpoint(true);
        requestUpdate();
      }
      break;
    case Key::Previous: changeTrack(-1); break;
    case Key::Next: changeTrack(1); break;
    default: break;  // Ignore unknown module notifications.
  }
}

void Mp3PlayerActivity::bluetoothAction(int value) {
  if (value == BT_OPEN && !bluetoothPanel) {
    openBluetooth();
    return;
  }
  if (!bluetoothPanel) return;
  if (value == BT_SPEAKER) {
    useSpeaker();
    return;
  }
  bool useConnected = false;
  {
    RenderLock lock;
    if (value == BT_USE) {
      useConnected = bluetooth.useReconnected();
    } else if (value == BT_SCAN && !bluetooth.busy()) {
      bluetoothPage = 0;
      bluetooth.scan();
    } else if (value == BT_PREV && bluetoothPage > 0) {
      --bluetoothPage;
    } else if (value == BT_NEXT && (bluetoothPage + 1) * BT_PAGE_SIZE < bluetooth.count()) {
      ++bluetoothPage;
    } else if (value >= 0) {
      bluetooth.connect(static_cast<size_t>(value));
    }
    closeRouting();
  }
  if (useConnected) resumeBluetooth();
  requestUpdate();
}

void Mp3PlayerActivity::bluetoothEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->bluetoothAction(!self->bluetoothPanel ? BT_OPEN : event.value);
}

void Mp3PlayerActivity::closeChapters() {
  {
    RenderLock lock;
    closeRouting();
    mappedInput.discardBufferedTouch();
    chapterPanel = false;
    chapters = {};
    nativeCoverShown = false;
  }
  ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  requestUpdate();
}

size_t Mp3PlayerActivity::chapterPageSize() const {
  const auto orientation = renderer.getOrientation();
  const bool landscape = orientation == GfxRenderer::Orientation::LandscapeClockwise ||
                         orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  return landscape ? Mp3PlaybackStore::CHAPTER_LANDSCAPE_PAGE_SIZE : Mp3PlaybackStore::CHAPTER_PAGE_SIZE;
}

void Mp3PlayerActivity::chapterAction(int value) {
  using Mp3PlaybackStore::PageDirection;
  if (bluetoothPanel) return;
  if (chapterPanel && chapterRowsPerPage != chapterPageSize()) {
    closeChapters();
    return;
  }
  if (value >= 0) {
    if (!chapterPanel || static_cast<size_t>(value) >= chapters.count) return;
    if (chapters.names[value] == title) {
      closeChapters();
      return;
    }
    if (player.state() == MetalioMp3Player::State::Starting) return;
    const auto slash = path.find_last_of('/');
    auto next = path.substr(0, slash + 1) + chapters.names[value];
    const bool paused = player.state() == MetalioMp3Player::State::Playing && player.isPaused();
    switchTrack(std::move(next), paused);
    ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
    return;
  }
  const bool opening = value == CHAPTER_OPEN && !chapterPanel;
  const bool previous = chapterPanel && value == CHAPTER_PREV && chapters.hasPrevious;
  const bool next = chapterPanel && value == CHAPTER_NEXT && chapters.hasNext;
  if (!opening && !previous && !next) return;
  const auto& anchor = opening ? title : previous ? chapters.names[0] : chapters.names[chapters.count - 1];
  const size_t limit = chapterPageSize();
  const auto direction = opening ? PageDirection::FromAnchor : previous ? PageDirection::Before : PageDirection::After;
  auto page = Mp3PlaybackStore::chapterPage(path, anchor, direction, limit);
  if (!opening && page.count == 0) return;
  {
    RenderLock lock;
    closeRouting();
    mappedInput.discardBufferedTouch();
    chapters = std::move(page);
    chapterRowsPerPage = limit;
    chapterPanel = true;
    nativeCoverShown = false;
  }
  requestUpdate();
}

void Mp3PlayerActivity::chapterEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->chapterAction(event.value);
}

void Mp3PlayerActivity::closeTimerPanel() {
  {
    RenderLock lock;
    closeRouting();
    mappedInput.discardBufferedTouch();
    timerPanel = false;
    nativeCoverShown = false;
  }
  ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  requestUpdate();
}

void Mp3PlayerActivity::timerAction(int16_t value) {
  if (bluetoothPanel || chapterPanel) return;
  if (value == Mp3SleepTimer::Open && !timerPanel) {
    {
      RenderLock lock;
      closeRouting();
      mappedInput.discardBufferedTouch();
      timerPanel = true;
      nativeCoverShown = false;
    }
    requestUpdate();
    return;
  }
  if (!timerPanel) return;
  {
    RenderLock lock;
    if (!sleepTimer.set(value, millis())) return;
    previousTimerMinutes = sleepTimer.remainingMinutes(millis());
  }
  closeTimerPanel();
}

bool Mp3PlayerActivity::audioSleepPending() const {
  return sleepTimer.defersIdleSleep(player.active() && !player.isPaused());
}

bool Mp3PlayerActivity::audioSleepDue() {
  if (timerExpired) return true;
  if (!sleepTimer.expires(millis(), player.state() == MetalioMp3Player::State::Finished)) return false;
  timerExpired = true;
  player.setPaused(true);
  outputPaused = true;
  return true;
}

void Mp3PlayerActivity::updateTimerDisplay() {
  const uint32_t minutes = sleepTimer.remainingMinutes(millis());
  if (minutes != previousTimerMinutes) {
    previousTimerMinutes = minutes;
    requestUpdate();
  }
}

void Mp3PlayerActivity::loop() {
  using Button = MappedInputManager::Button;
  if (audioSleepDue()) return;
  updateTimerDisplay();
  if (mappedInput.wasReleased(Button::Back)) {
    if (bluetoothPanel) useSpeaker();
    else if (chapterPanel) closeChapters();
    else if (timerPanel) closeTimerPanel();
    else finish();
    return;
  }
  pollBluetooth();
  if (chapterPanel && chapterRowsPerPage != chapterPageSize()) {
    closeChapters();
    return;
  }
  const auto route = routeTouch(mappedInput);
  if (route.routed && app.invalidated()) requestUpdate();
  if (route) return;
  if (bluetoothPanel) {
    if (mappedInput.wasReleased(Button::Left) || mappedInput.wasReleased(Button::Up)) bluetoothAction(BT_PREV);
    if (mappedInput.wasReleased(Button::Right) || mappedInput.wasReleased(Button::Down)) bluetoothAction(BT_NEXT);
    return;
  }
  if (chapterPanel) {
    if (mappedInput.wasReleased(Button::NavPrevious)) chapterAction(CHAPTER_PREV);
    if (mappedInput.wasReleased(Button::NavNext)) chapterAction(CHAPTER_NEXT);
  } else if (!timerPanel) {
    if (ignoreConfirmRelease) {
      if (!mappedInput.isPressed(Button::Confirm)) ignoreConfirmRelease = false;
    } else if (mappedInput.wasReleased(Button::Confirm)) {
      primary();
    }
  }
  const int volumeStep = mappedInput.audioVolumeStep();
  if (!chapterPanel && !timerPanel && volumeStep != 0) changeVolume(5 * volumeStep);
  const auto current = player.state();
  if (current == MetalioMp3Player::State::Finished && !handledFinish) {
    if (audioSleepDue()) return;
    advance();
    requestUpdate();
    return;
  }
  checkpoint();
  if (previousState != current || (!chapterPanel && !timerPanel && current == MetalioMp3Player::State::Playing && !player.isPaused() &&
                                  millis() - previousUpdate >= UPDATE_MS)) {
    previousState = current;
    previousUpdate = millis();
    requestUpdate();
  }
}

void Mp3PlayerActivity::screenEntry(UiScreen& screen, void* context) {
  static_cast<Mp3PlayerActivity*>(context)->buildScreen(screen);
}

void Mp3PlayerActivity::buildBluetoothScreen(UiScreen& screen) {
  coverRect = {};
  catalogScreenHeader(screen, renderer, tr(STR_MP3_BT));
  const auto& theme = screen.theme();
  screen.insetContent(fui::Insets{theme.spaceSm, theme.spaceSm, 0, theme.spaceSm});
  auto style = theme.bodyText;
  style.align = fui::TextAlign::Center;
  style.maxLines = 1;
  const int16_t gap = theme.spaceSm;
  const int16_t line = screen.target().lineHeight(style.font);
  using BtState = HalMetalioBluetooth::State;
  const auto state = bluetooth.state();
  const char* status = tr(STR_MP3_BT_SEARCH);
  switch (state) {
    case BtState::Preparing:
    case BtState::ModePending: status = tr(STR_MP3_BT_SWITCH); break;
    case BtState::Scanning: break;
    case BtState::Ready:
      status = bluetooth.count() ? tr(STR_MP3_BT_DEVICES) : tr(STR_MP3_BT_NONE);
      break;
    case BtState::Connecting: status = tr(STR_MP3_BT_CONNECTING); break;
    case BtState::Reconnected: status = tr(STR_MP3_BT_RECONNECTED); break;
    case BtState::Connected: status = tr(STR_MP3_BT_ACTIVE); break;
    case BtState::Lost: status = tr(STR_MP3_BT_LOST); break;
    default: status = tr(STR_MP3_BT_FAILED); break;
  }
  style.bold = true;
  screen.target().text(screen.takeTop(line, gap), status, style);
  const int16_t height = static_cast<int16_t>(
      std::min<int>(theme.rowHeight, std::max<int>(18, (screen.body().height - 5 * gap) / 5)));
  fui::ButtonProps button;
  button.action = BLUETOOTH;
  const size_t start = bluetoothPage * BT_PAGE_SIZE;
  if (state == BtState::Ready) {
    for (size_t i = start; i < std::min(start + BT_PAGE_SIZE, bluetooth.count()); ++i) {
      const auto& device = bluetooth.device(i);
      button.label = device.name[0] ? device.name : device.address;
      button.value = static_cast<int32_t>(i);
      screen.button(button, screen.takeTop(height, gap));
    }
    if (bluetooth.count() > BT_PAGE_SIZE) {
      const auto band = screen.takeTop(height, gap);
      const int16_t half = (band.width - gap) / 2;
      button.label = "<";
      button.value = BT_PREV;
      button.enabled = bluetoothPage > 0;
      screen.button(button, fui::Rect{band.x, band.y, half, band.height});
      button.label = ">";
      button.value = BT_NEXT;
      button.enabled = (bluetoothPage + 1) * BT_PAGE_SIZE < bluetooth.count();
      screen.button(button, fui::Rect{static_cast<int16_t>(band.x + half + gap), band.y, half, band.height});
    }
  }
  const auto band = screen.takeTop(height, gap);
  const int16_t half = (band.width - gap) / 2;
  button.label = state == BtState::Reconnected ? tr(STR_MP3_BT_USE) : tr(STR_MP3_BT_SCAN);
  button.value = state == BtState::Reconnected ? BT_USE : BT_SCAN;
  button.enabled = !bluetooth.busy();
  screen.button(button, fui::Rect{band.x, band.y, half, band.height});
  button.label = tr(STR_MP3_BT_SPEAKER);
  button.value = BT_SPEAKER;
  button.enabled = true;
  screen.button(button, fui::Rect{static_cast<int16_t>(band.x + half + gap), band.y, half, band.height});
}

void Mp3PlayerActivity::buildChapterScreen(UiScreen& screen) {
  coverRect = {};
  catalogScreenHeader(screen, renderer, tr(STR_SELECT_CHAPTER));
  if (chapterRowsPerPage != chapterPageSize()) return;
  const auto& theme = screen.theme();
  screen.insetContent(fui::Insets{theme.spaceSm, theme.spaceSm, 0, theme.spaceSm});
  if (!chapters.count) {
    catalogCenteredBlock(screen, {{tr(STR_NO_FILES_FOUND)}});
    return;
  }
  const int16_t gap = theme.spaceSm;
  const auto navigation = screen.takeBottom(Mp3PlayerLayout::chapterNavigationHeight(theme.rowHeight), gap);
  fui::ButtonProps button;
  button.action = CHAPTER;
  button.icon = mp3Icons::PagePrevious;
  button.iconSize = Mp3PlayerLayout::chapterArrowSize(navigation.height);
  button.value = CHAPTER_PREV;
  button.enabled = chapters.hasPrevious;
  const int16_t half = (navigation.width - gap) / 2;
  screen.button(button, fui::Rect{navigation.x, navigation.y, half, navigation.height});
  button.icon = mp3Icons::PageNext;
  button.value = CHAPTER_NEXT;
  button.enabled = chapters.hasNext;
  screen.button(button, fui::Rect{static_cast<int16_t>(navigation.x + half + gap), navigation.y, half,
                                 navigation.height});
  const uint32_t total = player.durationSeconds();
  char duration[24]{};
  if (total) {
    snprintf(duration, sizeof(duration), "%02lu:%02lu:%02lu", static_cast<unsigned long>(total / 3600),
             static_cast<unsigned long>((total / 60) % 60), static_cast<unsigned long>(total % 60));
  }
  struct Rows {
    const Mp3PlayerActivity& activity;
    const char* duration;
    bool selectable;
  } rows{*this, duration, player.state() != MetalioMp3Player::State::Starting};
  fui::ListProps list;
  list.count = chapters.count;
  list.action = CHAPTER;
  list.inputMask = fui::InputDefault;
  list.rowHeight = Mp3PlayerLayout::chapterRowHeight(screen.body().height, theme.rowHeight, chapterRowsPerPage);
  list.rowGap = 0;
  list.rowPaddingY = 0;
  list.scrollIndicator = false;
  list.rowProviderCtx = &rows;
  list.rowProvider = [](void* context, uint16_t index, fui::ListItem& item) {
    const auto& row = *static_cast<Rows*>(context);
    const auto& self = row.activity;
    const auto& filename = self.chapters.names[index];
    const bool current = filename == self.title;
    item.label = filename.c_str();
    item.bold = current;
    item.value = current && row.duration[0] ? row.duration : nullptr;
    item.actionValue = index;
    item.enabled = current || row.selectable;
  };
  for (size_t i = 0; i < chapters.count; ++i) {
    if (chapters.names[i] == title) list.selectedIndex = i;
  }
  screen.list(list, screen.body().height);
}

void Mp3PlayerActivity::buildTimerScreen(UiScreen& screen) {
  coverRect = {};
  catalogScreenHeader(screen, renderer, tr(STR_MP3_SLEEP_TIMER));
  const auto& theme = screen.theme();
  const int16_t gap = theme.spaceSm;
  screen.insetContent(fui::Insets{gap, gap, gap, gap});
  auto style = theme.bodyText;
  style.align = fui::TextAlign::Center;
  style.maxLines = 1;
  char remaining[32];
  const int16_t selected = sleepTimer.selection();
  const char* status = tr(STR_MP3_SLEEP_OFF);
  if (selected == Mp3SleepTimer::ChapterEnd) status = tr(STR_MP3_SLEEP_CHAPTER);
  else if (selected > 0) {
    snprintf(remaining, sizeof(remaining), tr(STR_SLEEP_TIMER_VALUE_FORMAT),
             static_cast<unsigned>(sleepTimer.remainingMinutes(millis())));
    status = remaining;
  }
  screen.target().text(screen.takeTop(screen.target().lineHeight(style.font), gap), status, style);
  constexpr int count = sizeof(Mp3SleepTimer::Options) / sizeof(Mp3SleepTimer::Options[0]);
  const int columns = Mp3PlayerLayout::timerColumns(screen.frame().screen());
  const int16_t height = Mp3PlayerLayout::timerRowHeight(screen.body().height, theme.rowHeight, gap, count, columns);
  for (int i = 0; i < count; i += columns) {
    const auto row = screen.takeTop(height, gap);
    for (int j = 0; j < columns && i + j < count; ++j) {
      const auto option = Mp3SleepTimer::Options[i + j];
      char label[32];
      fui::ButtonProps button;
      button.action = TIMER;
      button.value = option;
      button.state = option == selected ? fui::StateSelected : fui::StateNormal;
      if (option == Mp3SleepTimer::Off) button.label = tr(STR_MP3_SLEEP_OFF);
      else if (option == Mp3SleepTimer::ChapterEnd) button.label = tr(STR_MP3_SLEEP_CHAPTER_END);
      else {
        snprintf(label, sizeof(label), tr(STR_SLEEP_TIMER_VALUE_FORMAT), static_cast<unsigned>(option));
        button.label = label;
      }
      screen.button(button, Mp3PlayerLayout::timerCell(row, gap, columns, count, i + j));
    }
  }
}

void Mp3PlayerActivity::buildScreen(UiScreen& screen) {
  if (bluetoothPanel) {
    buildBluetoothScreen(screen);
    return;
  }
  if (chapterPanel) {
    buildChapterScreen(screen);
    return;
  }
  if (timerPanel) {
    buildTimerScreen(screen);
    return;
  }
  const auto& bluetoothIcon = bluetoothOutput ? mp3Icons::Bluetooth : mp3Icons::BluetoothOff;
  const auto& timerIcon = sleepTimer.active() ? mp3Icons::SleepTimerOn : mp3Icons::SleepTimerOff;
#if CROSSPOINT_GRAY_UI
  {
    const GfxRenderer::ScopedGray4Mask grayIcon(renderer, bluetoothIcon.data,
                                               bluetoothOutput ? mp3Icons::BluetoothGray4 : mp3Icons::BluetoothOffGray4,
                                               mp3Icons::BluetoothSize, mp3Icons::BluetoothGraySize);
    catalogScreenHeader(screen, renderer, tr(STR_MP3_PLAYER), bluetoothIcon, BLUETOOTH, timerIcon, TIMER,
                        Mp3SleepTimer::Open);
  }
#else
  catalogScreenHeader(screen, renderer, tr(STR_MP3_PLAYER), bluetoothIcon, BLUETOOTH, timerIcon, TIMER,
                        Mp3SleepTimer::Open);
#endif
  const auto& theme = screen.theme();
  const auto state = player.state();
  const char* statusLabel = tr(STR_MP3_READY);
  switch (state) {
    case MetalioMp3Player::State::Idle:
      break;
    case MetalioMp3Player::State::Starting:
      statusLabel = player.durationSeconds() ? tr(STR_LOADING) : tr(STR_INDEXING);
      break;
    case MetalioMp3Player::State::Playing:
      statusLabel = nullptr;  // The play/pause button already indicates the playback state.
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
  screen.insetContent(fui::Insets{0, theme.spaceSm, 0, theme.spaceSm});
  const auto& tags = artwork.tags();
  const bool hasAlbum = tags.album[0] != '\0';
  const bool hasArtist = tags.artist[0] != '\0';
  const char* track = tags.title[0] ? tags.title.data() : title.c_str();
  const bool compact = screen.body().height < 320;
  const int16_t gap = theme.spaceSm;
  const bool spacious = screen.body().height >= 540;
  const int16_t controlGap = spacious ? 0 : gap;
  auto timeStyle = theme.smallText;
  timeStyle.maxLines = 1;
  const int16_t timeLine = screen.target().lineHeight(timeStyle.font);
  // UI coordinates are logical; the extra 10 panel pixels are rounded to the nearest logical pixel.
  const auto progressGap = static_cast<int16_t>(std::lround(10.0f / renderer.uiScale()));
  const auto controls = Mp3PlayerLayout::reserve(screen, line, timeLine, theme.rowHeight, gap, controlGap, progressGap);
  const auto& band = controls.volume;
  const auto seekBand = Mp3PlayerLayout::insetMedia(controls.media, progressGap);
  auto progressBand = controls.progress;
  const auto& timeBand = controls.time;

  const char* heading = hasAlbum ? tags.album.data() : track;
  style.bold = true;
  const int16_t titleLines =
      !compact && screen.target().measureText(style.font, heading, style).width > screen.body().width ? 2 : 1;
  style.maxLines = titleLines;
  screen.target().text(screen.takeTop(line * titleLines, gap), heading, style);
  style.maxLines = 1;
  if (hasArtist) screen.target().text(screen.takeTop(line, gap), tags.artist.data(), style);
  style.bold = false;

  // The remaining area is reserved for art; preserve its aspect ratio.
  if (artwork.hasCover()) screen.takeTop(progressGap);
  const int coverHeight = screen.body().height;
  coverRect = {};
  if (artwork.hasCover() && coverHeight >= 60) {
    HalFile cover;
    if (Storage.openFileForRead("MP3", Mp3Artwork::CACHE_PATH, cover)) {
      Bitmap bitmap(cover);
      if (bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.is1Bit()) {
        int width = renderer.bitmapWidth(bitmap), height = renderer.bitmapHeight(bitmap);
        if (width > 0 && height > 0 && screen.body().width > 0) {
          const float ratio = std::min({1.0f, float(screen.body().width) / width, float(coverHeight) / height});
          width = std::max(1, int(width * ratio));
          height = std::max(1, int(height * ratio));
          const auto coverBand = screen.body();
          coverRect = fui::Rect{static_cast<int16_t>(coverBand.x + (coverBand.width - width) / 2), coverBand.y,
                                static_cast<int16_t>(width), static_cast<int16_t>(height)};
          // Also keep the framebuffer preview for fallback and screenshots.
          if (!renderer.drawBitmap(bitmap, coverRect.x, coverRect.y, coverRect.width, coverRect.height)) {
            coverRect = {};
          } else {
            // Keep the 1-panel-pixel frame outside the cover: native gray compositing
            // replaces only the image pixels, so the frame survives either draw path.
            int x = coverRect.x, y = coverRect.y, w = coverRect.width, h = coverRect.height;
            renderer.physicalRect(x, y, w, h);
            const auto frame = Mp3PlayerLayout::bitmapFrame(x, y, w, h, bitmap.getWidth(), bitmap.getHeight(),
                                                           renderer.uiScale() != 1.0f);
            const GfxRenderer::PhysicalScope physical(renderer);
            renderer.drawRect(frame.x, frame.y, frame.width, frame.height);
          }
        }
      }
    }
  }
  const auto chapterBand = Mp3PlayerLayout::chapterForCover(controls.chapter, coverRect, gap);
  auto chapterStyle = theme.smallText;
  chapterStyle.align = fui::TextAlign::Center;
  chapterStyle.maxLines = 1;
  if (chapterBand.height > 0) {
    if (!statusLabel) screen.target().text(chapterBand, hasAlbum ? track : tr(STR_SELECT_CHAPTER), chapterStyle);
    screen.frame().hit(chapterBand, CHAPTER, CHAPTER_OPEN);
  }
  style.maxLines = 1;
  const uint32_t sec = player.elapsedSeconds();
  const uint32_t total = player.durationSeconds();
  char elapsed[24], duration[24];
  const auto format = [](char* out, size_t n, uint32_t seconds) {
    snprintf(out, n, "%02lu:%02lu:%02lu", static_cast<unsigned long>(seconds / 3600),
             static_cast<unsigned long>((seconds / 60) % 60), static_cast<unsigned long>(seconds % 60));
  };
  format(elapsed, sizeof(elapsed), sec);
  if (total) format(duration, sizeof(duration), total);
  else snprintf(duration, sizeof(duration), "--:--:--");

  const int16_t iconSize = std::max(1, std::min({32, int(seekBand.height) - 4, seekBand.width / 5 - 4}));
  const auto mediaSlot = [&](int slot) { return Mp3PlayerLayout::mediaSlot(seekBand, slot); };
  // Match the visible ink edges, not the full button hit areas or bitmap padding.
  const auto firstIcon = fui::centeredRect(mediaSlot(0), fui::Size{iconSize, iconSize});
  const auto lastIcon = fui::centeredRect(mediaSlot(4), fui::Size{iconSize, iconSize});
  const int outerMargin = (mp3Icons::TrackOuterMargin * iconSize + mp3Icons::Previous.width / 2) /
                          mp3Icons::Previous.width;
  const int16_t left = firstIcon.x + outerMargin;
  const int16_t right = lastIcon.right() - outerMargin;
  progressBand.x = left;
  progressBand.width = std::max(0, int(right) - left);

  // Use the reserved small-font band just above the fixed progress bar.
  if (timeBand.height >= timeLine && timeLine > 0 && progressBand.width > 0) {
    const int16_t half = progressBand.width / 2;
    timeStyle.align = fui::TextAlign::Left;
    screen.target().text(fui::Rect{left, timeBand.y, half, timeLine}, elapsed, timeStyle);
    timeStyle.align = fui::TextAlign::Right;
    screen.target().text(fui::Rect{static_cast<int16_t>(left + half), timeBand.y,
                                  static_cast<int16_t>(progressBand.width - half), timeLine}, duration, timeStyle);
    if (sleepTimer.active()) {
      char remaining[24];
      const char* timerLabel = tr(STR_MP3_SLEEP_CHAPTER);
      if (sleepTimer.selection() > 0) {
        snprintf(remaining, sizeof(remaining), tr(STR_SLEEP_TIMER_VALUE_FORMAT),
                 static_cast<unsigned>(sleepTimer.remainingMinutes(millis())));
        timerLabel = remaining;
      }
      const int side = std::max(screen.target().measureText(timeStyle.font, elapsed, timeStyle).width,
                                screen.target().measureText(timeStyle.font, duration, timeStyle).width) + gap;
      const int center = progressBand.width - 2 * side;
      if (center >= screen.target().measureText(timeStyle.font, timerLabel, timeStyle).width) {
        timeStyle.align = fui::TextAlign::Center;
        screen.target().text(fui::Rect{static_cast<int16_t>(left + side), timeBand.y,
                                      static_cast<int16_t>(center), timeLine}, timerLabel, timeStyle);
      }
    }
  }
  fui::ProgressBarProps progress;
  progress.value = static_cast<int32_t>(sec);
  progress.max = static_cast<int32_t>(total);
  progress.border = fui::Paint::solid(fui::Color::Black);
  progress.borderWidth = 1;
  fui::progressBar(screen.frame(), progressBand, progress);

  const bool playing = state == MetalioMp3Player::State::Playing;
  const bool canChangeTrack = state != MetalioMp3Player::State::Starting;
  const auto mediaButton = [&](int slot, fui::BitmapRef icon, fui::ActionId action, int16_t value, bool enabled) {
    fui::ButtonProps button;
    button.icon = icon;
    button.action = action;
    button.value = value;
    button.enabled = enabled;
    button.padding = fui::Insets{2, 2, 2, 2};
    button.iconSize = iconSize;
    screen.button(button, mediaSlot(slot));
  };
  mediaButton(0, mp3Icons::Previous, NAVIGATE, -1, canChangeTrack);
  mediaButton(1, mp3Icons::Rewind, NAVIGATE, -30, playing);
  mediaButton(2, playing && !player.isPaused() ? mp3Icons::Pause : mp3Icons::Play, PLAY_PAUSE, 0, canChangeTrack);
  mediaButton(3, mp3Icons::Forward, NAVIGATE, 30, playing);
  mediaButton(4, mp3Icons::Next, NAVIGATE, 1, canChangeTrack);

  if (bluetoothOutput) {
    screen.target().text(band, tr(STR_MP3_BT), style);
  } else {
    char volumeText[64];
    snprintf(volumeText, sizeof(volumeText), "%s: %u%%", tr(STR_MP3_VOLUME), static_cast<unsigned>(player.volume()));
    const int16_t sideWidth = (band.width - 2 * theme.spaceSm) / 4;
    const int16_t middleWidth = band.width - 2 * (sideWidth + theme.spaceSm);
    fui::ButtonProps volumeButton;
    volumeButton.icon = mp3Icons::Minus;
    volumeButton.iconSize = std::max(1, std::min({36, int(band.height) - 4, int(sideWidth) - 8}));
    volumeButton.action = VOLUME;
    volumeButton.value = -5;
    screen.button(volumeButton, fui::Rect{band.x, band.y, sideWidth, band.height});
    screen.target().text(fui::Rect{static_cast<int16_t>(band.x + sideWidth + theme.spaceSm),
                                    band.y, middleWidth, band.height}, volumeText, style);
    volumeButton.icon = mp3Icons::Plus;
    volumeButton.value = 5;
    screen.button(volumeButton, fui::Rect{static_cast<int16_t>(band.x + band.width - sideWidth),
                                         band.y, sideWidth, band.height});
  }

  // Replace the chapter text immediately below the cover, without moving the controls.
  if (statusLabel && chapterBand.height >= timeLine && timeLine > 0) {
    fui::PopupProps popup;
    popup.message = statusLabel;
    popup.text = theme.smallText;
    popup.text.align = fui::TextAlign::Center;
    popup.text.maxLines = 1;
    popup.styles = theme.popup;
    popup.styles.normal.border = fui::Paint::solid(fui::Color::Black);
    popup.styles.normal.borderWidth = 1;
    const int16_t paddingY = std::min<int16_t>(gap, (chapterBand.height - timeLine) / 2);
    popup.padding = fui::Insets{paddingY, gap, paddingY, gap};
    fui::popup(screen.frame(), chapterBand, popup);
  }
}

void Mp3PlayerActivity::render(RenderLock&&) {
  renderer.clearScreen();
  renderUi();
  const auto state = player.state();
  const char* primaryLabel = state == MetalioMp3Player::State::Starting ? "" :
      (state == MetalioMp3Player::State::Playing && !player.isPaused() ? tr(STR_MP3_PAUSE) : tr(STR_MP3_PLAY));
  const auto labels = bluetoothPanel ? mappedInput.mapLabels(tr(STR_MP3_BT_SPEAKER), "", "<", ">") :
                      chapterPanel ? mappedInput.mapLabels(tr(STR_BACK), "", "<", ">") :
                      timerPanel ? mappedInput.mapLabels(tr(STR_BACK), "", "", "") :
                                         mappedInput.mapLabels(tr(STR_BACK), primaryLabel, bluetoothOutput ? "" : "-",
                                                               bluetoothOutput ? "" : "+");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
#if CROSSPOINT_GRAY_UI
  if (coverRect.width > 0 && coverRect.height > 0) {
    HalFile cover;
    if (Storage.openFileForRead("MP3", Mp3Artwork::CACHE_PATH, cover)) {
      Bitmap bitmap(cover);
      if (bitmap.parseHeaders() == BmpReaderError::Ok &&
          renderer.displayGray16Bitmap(bitmap, coverRect.x, coverRect.y, coverRect.width, coverRect.height,
                                       0, 0, true, nativeCoverShown)) {
        nativeCoverShown = true;
        return;
      }
    }
  }
  if (!bluetoothPanel && renderer.displayNativeGrayFrame()) {
    nativeCoverShown = false;
    return;
  }
#endif
  nativeCoverShown = false;
  renderer.displayBuffer();
}
#endif
