#if HU_METALIO_MP3
#include "Mp3PlayerActivity.h"

#include "Mp3PlayerIcons.h"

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
constexpr fui::ActionId SEEK = 3;
constexpr fui::ActionId BLUETOOTH = 4;
constexpr fui::ActionId TRACK = 5;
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
  app.on(SEEK, &Mp3PlayerActivity::seekEvent, this);
  app.on(TRACK, &Mp3PlayerActivity::trackEvent, this);
  app.on(BLUETOOTH, &Mp3PlayerActivity::bluetoothEvent, this);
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
  saveBluetoothTrace();
  if (!sleeping) Mp3PlaybackStore::saveLastTrack(path, false, preferBluetooth);
  bluetooth.end();
  artwork.clear();
  Activity::onExit();
}

void Mp3PlayerActivity::prepareForSleep() {
  sleeping = true;
  stopAndSave();
  saveBluetoothTrace();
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

void Mp3PlayerActivity::trackEvent(const fui::ActionEvent& event, void* context) {
  auto* self = static_cast<Mp3PlayerActivity*>(context);
  self->app.clearTapFlash();
  self->changeTrack(event.value);
  self->requestUpdate();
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
  if (!remoteTraceActive) {
    remoteTraceStart = millis();
    remoteTraceActive = true;
  }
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
      bluetoothPanel = true;
      bluetoothPage = 0;
      nativeCoverShown = false;
    }
  }
  if (changed) requestUpdate();
  const auto priorVolume = player.volume();
  uint8_t code;
  while (bluetoothOutput && bluetooth.takeRemoteCode(code)) handleBluetoothRemote(code);
  if (player.volume() != priorVolume) {
    Mp3PlaybackStore::saveVolume(player.volume());
    requestUpdate();
  }
}

void Mp3PlayerActivity::handleBluetoothRemote(uint8_t code) {
  if (remoteTraceCount < remoteTrace.size()) {
    remoteTrace[remoteTraceCount++] = {millis() - remoteTraceStart, code};
  } else {
    remoteTraceFull = true;
  }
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
    case Key::VolumeUp: player.changeVolume(5); break;
    case Key::VolumeDown: player.changeVolume(-5); break;
    default: break;  // Unverified module codes are only recorded.
  }
}

void Mp3PlayerActivity::saveBluetoothTrace() {
  if (!remoteTraceActive) return;
  remoteTraceActive = false;
  HalFile file;
  if (!Storage.openFileForWrite("MP3", "/bt-remote-071.txt", file)) return;
  constexpr char header[] = "HU-METALIO-PLUS-071: milliseconds, BH1098 AVRCP code\n";
  if (file.write(header, sizeof(header) - 1) != sizeof(header) - 1) return;
  for (size_t i = 0; i < remoteTraceCount; ++i) {
    char row[32];
    const int n = std::snprintf(row, sizeof(row), "%lu,%u\n",
                               static_cast<unsigned long>(remoteTrace[i].ms),
                               static_cast<unsigned>(remoteTrace[i].code));
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(row) || file.write(row, n) != static_cast<size_t>(n)) return;
  }
  if (remoteTraceFull) {
    constexpr char full[] = "Trace full\n";
    file.write(full, sizeof(full) - 1);
  }
  file.close();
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

void Mp3PlayerActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    if (bluetoothPanel) useSpeaker();
    else finish();
    return;
  }
  pollBluetooth();
  const auto route = routeTouch(mappedInput);
  if (route.routed && app.invalidated()) requestUpdate();
  if (route) return;
  if (bluetoothPanel) {
    if (mappedInput.wasReleased(Button::Left) || mappedInput.wasReleased(Button::Up)) bluetoothAction(BT_PREV);
    if (mappedInput.wasReleased(Button::Right) || mappedInput.wasReleased(Button::Down)) bluetoothAction(BT_NEXT);
    return;
  }
  if (ignoreConfirmRelease) {
    if (!mappedInput.isPressed(Button::Confirm)) ignoreConfirmRelease = false;
  } else if (mappedInput.wasReleased(Button::Confirm)) {
    primary();
  }
  if (mappedInput.wasReleased(Button::Left) || mappedInput.wasReleased(Button::Down)) changeVolume(-5);
  if (mappedInput.wasReleased(Button::Right) || mappedInput.wasReleased(Button::Up)) changeVolume(5);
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

void Mp3PlayerActivity::buildScreen(UiScreen& screen) {
  if (bluetoothPanel) {
    buildBluetoothScreen(screen);
    return;
  }
  catalogScreenHeader(screen, renderer, tr(STR_MP3_PLAYER),
                      bluetoothOutput ? mp3Icons::Bluetooth : mp3Icons::BluetoothOff, BLUETOOTH);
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
  const int16_t chapterGap = spacious ? 3 * gap : gap;
  const int16_t timeGap = spacious ? 4 * gap : gap;
  const int16_t controlGap = spacious ? 0 : gap;
  const char* heading = hasAlbum ? tags.album.data() : track;
  style.bold = true;
  const int16_t titleLines =
      !compact && screen.target().measureText(style.font, heading, style).width > screen.body().width ? 2 : 1;
  style.maxLines = titleLines;
  screen.target().text(screen.takeTop(line * titleLines, gap), heading, style);
  style.maxLines = 1;
  if (hasArtist) screen.target().text(screen.takeTop(line, gap), tags.artist.data(), style);
  style.bold = false;

  // Reserve the exact control bands and their gaps before fitting the cover.
  // Normal playback and pause share the same layout; exceptional states keep a status line.
  const int controlHeight = (1 + (hasAlbum ? 1 : 0) + (statusLabel ? 1 : 0)) * line +
                            2 * theme.rowHeight + 12 + (hasAlbum ? chapterGap : 0) +
                            (statusLabel ? gap : 0) + timeGap + 2 * controlGap + gap;
  const int coverHeight = int(screen.body().height) - controlHeight - gap;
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
          const auto band = screen.takeTop(static_cast<int16_t>(height), gap);
          coverRect = fui::Rect{static_cast<int16_t>(band.x + (band.width - width) / 2), band.y,
                                static_cast<int16_t>(width), static_cast<int16_t>(height)};
          // Also keep the framebuffer preview for fallback and screenshots.
          if (!renderer.drawBitmap(bitmap, coverRect.x, coverRect.y, coverRect.width, coverRect.height)) {
            coverRect = {};
          }
        }
      }
    }
  }
  if (hasAlbum) screen.target().text(screen.takeTop(line, chapterGap), track, style);
  if (statusLabel) screen.target().text(screen.takeTop(line, gap), statusLabel, style);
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

  // Keep the 067 vertical budget so the cover and control rows do not move.
  const auto timeBand = screen.takeTop(line, timeGap);
  auto progressBand = screen.takeTop(12, controlGap);
  const auto seekBand = screen.takeTop(theme.rowHeight, controlGap);
  const int16_t iconSize = std::max(1, std::min({32, int(seekBand.height) - 4, seekBand.width / 5 - 4}));
  const auto mediaSlot = [&](int slot) {
    const int16_t x = seekBand.x + seekBand.width * slot / 5;
    const int16_t right = seekBand.x + seekBand.width * (slot + 1) / 5;
    return fui::Rect{x, seekBand.y, static_cast<int16_t>(right - x), seekBand.height};
  };
  // Match the visible ink edges, not the full button hit areas or bitmap padding.
  const auto firstIcon = fui::centeredRect(mediaSlot(0), fui::Size{iconSize, iconSize});
  const auto lastIcon = fui::centeredRect(mediaSlot(4), fui::Size{iconSize, iconSize});
  const int outerMargin = (mp3Icons::TrackOuterMargin * iconSize + mp3Icons::Previous.width / 2) /
                          mp3Icons::Previous.width;
  const int16_t left = firstIcon.x + outerMargin;
  const int16_t right = lastIcon.right() - outerMargin;
  progressBand.x = left;
  progressBand.width = std::max(0, int(right) - left);

  // The target uses logical coordinates. Move the smaller time line's center
  // 16 physical pixels down, clamped to the available space above the bar.
  auto timeStyle = theme.smallText;
  timeStyle.maxLines = 1;
  const int16_t timeLine = screen.target().lineHeight(timeStyle.font);
  const int timeShift = static_cast<int>(std::lround(16.0f / renderer.uiScale()));
  const int availableTime = progressBand.y - timeBand.y;
  if (timeLine > 0 && availableTime >= timeLine && progressBand.width > 0) {
    const int16_t timeY = timeBand.y +
                         std::clamp((timeBand.height - timeLine) / 2 + timeShift, 0, availableTime - timeLine);
    const int16_t half = progressBand.width / 2;
    timeStyle.align = fui::TextAlign::Left;
    screen.target().text(fui::Rect{left, timeY, half, timeLine}, elapsed, timeStyle);
    timeStyle.align = fui::TextAlign::Right;
    screen.target().text(fui::Rect{static_cast<int16_t>(left + half), timeY,
                                  static_cast<int16_t>(progressBand.width - half), timeLine}, duration, timeStyle);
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
  mediaButton(0, mp3Icons::Previous, TRACK, -1, canChangeTrack);
  mediaButton(1, mp3Icons::Rewind, SEEK, -30, playing);
  mediaButton(2, playing && !player.isPaused() ? mp3Icons::Pause : mp3Icons::Play, PLAY_PAUSE, 0, canChangeTrack);
  mediaButton(3, mp3Icons::Forward, SEEK, 30, playing);
  mediaButton(4, mp3Icons::Next, TRACK, 1, canChangeTrack);

  char volumeText[64];
  snprintf(volumeText, sizeof(volumeText), "%s: %u%%", tr(STR_MP3_VOLUME), static_cast<unsigned>(player.volume()));
  const auto band = screen.takeTop(theme.rowHeight, theme.spaceSm);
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

void Mp3PlayerActivity::render(RenderLock&&) {
  renderer.clearScreen();
  renderUi();
  const auto state = player.state();
  const char* primaryLabel = state == MetalioMp3Player::State::Starting ? "" :
      (state == MetalioMp3Player::State::Playing && !player.isPaused() ? tr(STR_MP3_PAUSE) : tr(STR_MP3_PLAY));
  const auto labels = bluetoothPanel ? mappedInput.mapLabels(tr(STR_MP3_BT_SPEAKER), "", "<", ">") :
                                         mappedInput.mapLabels(tr(STR_BACK), primaryLabel, "-", "+");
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
#endif
  nativeCoverShown = false;
  renderer.displayBuffer();
}
#endif
