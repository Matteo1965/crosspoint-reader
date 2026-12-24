#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include <Epub.h>

#include <array>
#include <atomic>
#include <memory>

#include "EpubTextSearch.h"
#include "activities/UiListActivity.h"

class EpubReaderSearchActivity final : public UiListActivity {
 public:
  EpubReaderSearchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::shared_ptr<Epub> epub);
  void onEnter() override;
  bool preventAutoSleep() override { return phase.load() == Phase::Scanning; }

 private:
  enum class Phase { Keyboard, Scanning, Results };
  static constexpr size_t MAX_ROWS = epubSearch::BATCH_SIZE + 2;
  std::shared_ptr<Epub> epub;
  epubSearch::Batch results;
  epubSearch::Scanner scanner{results};
  std::atomic<Phase> phase{Phase::Keyboard};
  std::atomic<int> scanSpine{0};
  int spineCount = 0;
  int scanEnd = 0;
  int failedSpines = 0;
  epubSearch::Direction direction = epubSearch::Direction::Forward;
  std::array<std::array<char, 96>, MAX_ROWS> labels{};
  std::array<freeink::ui::ListItem, MAX_ROWS> rowItems{};
  int rowCount = 0;
  int firstHitRow = 0;

  void startScan(epubSearch::Direction direction, epubSearch::Position anchor);
  void scanOneSpine();
  void publishResults();
  void cancel();
  int listCount() const override;
  const char* headerTitle() const override;
  bool handleCustomInput() override;
  void activateIndex(int index) override;
  void buildScreen(UiScreen& screen) override;
};
#endif
