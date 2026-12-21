#pragma once

#if HU_METALIO_MP3
#include <array>

#include "activities/Activity.h"
#include "audio/Mp3Artwork.h"
#include "audio/Mp3PlaybackStore.h"
#include "components/UiAppHost.h"

class Mp3LibraryActivity final : public Activity, private UiAppHost {
 public:
  Mp3LibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return loaded < page.count; }

 private:
  Mp3PlaybackStore::BookPage page;
  Mp3PlaybackStore::LastTrack last;
  std::array<Mp3Artwork, Mp3PlaybackStore::BOOK_PAGE_SIZE> artwork;
  size_t loaded = 0;
  bool ignoreConfirmRelease = false;
  enum class Notice { None, NoResume, MemoryError };
  Notice notice = Notice::None;
  void showNotice(Notice value);
  void resumeLast();
  void loadPage(const std::string& anchor, Mp3PlaybackStore::PageDirection direction);
  void action(int value);
  void openPlayer(Mp3PlaybackStore::LastTrack record);
  void buildScreen(UiScreen& screen);
  void drawBook(UiScreen& screen, freeink::ui::Rect rect, size_t index);
  static void screenEntry(UiScreen& screen, void* context);
  static void footerEvent(const freeink::ui::ActionEvent& event, void* context);
  static void selectEvent(const freeink::ui::ActionEvent& event, void* context);
};
#endif
