#pragma once

#if HU_METALIO_MP3
#include <HalMetalioBluetooth.h>

#include "activities/Activity.h"
#include "audio/MetalioMp3Player.h"
#include "audio/Mp3Artwork.h"
#include "audio/Mp3PlaybackStore.h"
#include "components/UiAppHost.h"
#include "Mp3SleepTimer.h"

class Mp3PlayerActivity final : public Activity, private UiAppHost {
 public:
  Mp3PlayerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path,
                    bool resumePaused = false, bool preferBluetooth = false);
  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  bool audioSleepDue() override;
  bool audioSleepPending() const override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override {
    return (bluetoothPanel && bluetooth.busy()) || (player.active() && !player.isPaused());
  }

 private:
  std::string path;
  std::string title;
  HalMetalioBluetooth bluetooth;
  MetalioMp3Player player;
  Mp3Artwork artwork;
  bool resumePaused = false;
  bool preferBluetooth = false;
  bool sleeping = false;
  bool bluetoothPanel = false;
  bool chapterPanel = false;
  bool timerPanel = false;
  bool timerExpired = false;
  Mp3SleepTimer::Timer sleepTimer;
  uint32_t previousTimerMinutes = 0;
  Mp3PlaybackStore::ChapterPage chapters;
  size_t chapterRowsPerPage = 0;
  bool bluetoothOutput = false;
  uint32_t outputPosition = 0;
  bool outputPaused = false;
  size_t bluetoothPage = 0;
  freeink::ui::Rect coverRect{};
  bool nativeCoverShown = false;
  MetalioMp3Player::State previousState = MetalioMp3Player::State::Idle;
  uint32_t previousUpdate = 0;
  uint32_t previousSave = 0;
  uint32_t savedPosition = 0;
  bool handledFinish = false;
  bool playbackObserved = false;
  void startTrack(uint32_t position, bool paused = false);
  void checkpoint(bool force = false);
  void stopAndSave();
  void seekBy(int delta);
  void advance();
  void changeTrack(int direction);
  void switchTrack(std::string next, bool paused);
  bool ignoreConfirmRelease = false;
  void primary();
  void changeVolume(int delta);
  void saveForOutputChange();
  void openBluetooth();
  void useSpeaker();
  void pollBluetooth();
  void handleBluetoothRemote(uint8_t code);
  void resumeBluetooth();
  void bluetoothAction(int value);
  void buildBluetoothScreen(UiScreen& screen);
  size_t chapterPageSize() const;
  void chapterAction(int value);
  void closeChapters();
  void buildChapterScreen(UiScreen& screen);
  void timerAction(int16_t value);
  void closeTimerPanel();
  void updateTimerDisplay();
  void buildTimerScreen(UiScreen& screen);
  void buildScreen(UiScreen& screen);
  static void screenEntry(UiScreen& screen, void* context);
  static void primaryEvent(const freeink::ui::ActionEvent&, void* context);
  static void navigateEvent(const freeink::ui::ActionEvent& event, void* context);
  static void timerEvent(const freeink::ui::ActionEvent& event, void* context);
  static void volumeEvent(const freeink::ui::ActionEvent& event, void* context);
  static void chapterEvent(const freeink::ui::ActionEvent& event, void* context);
  static void bluetoothEvent(const freeink::ui::ActionEvent& event, void* context);
};
#endif
