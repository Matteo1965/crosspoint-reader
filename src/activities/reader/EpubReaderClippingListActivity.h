#pragma once

#include <array>

#include "ClippingListLayout.h"
#include "activities/UiListActivity.h"
#include "clippings/ClippingPreview.h"
#include "components/OptionPopup.h"

class EpubReaderClippingListActivity final : public UiListActivity {
 public:
  EpubReaderClippingListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  void rebuildRows();
  void refreshRowWindow(int start, int count);
  void changePage(int direction);
  void moveNote(int direction);
  static void pageAction(const freeink::ui::ActionEvent& event, void* user);
  void navigateButtons() override;
  void openSelected();
  void readSelected();
  void showDeleteConfirmation();
  void deleteSelected();

  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;
  const char* headerTitle() const override;

  static constexpr int ROW_WINDOW = clippingListLayout::MAX_ROWS;
  static constexpr freeink::ui::ActionId ACTION_PAGE = ACTION_USER;
  std::atomic<int> pageRows{1};
  std::array<std::array<char, 80>, ROW_WINDOW> labels{};
  std::array<std::array<char, clippingPreview::BUFFER_BYTES>, ROW_WINDOW> previews{};
  std::array<size_t, ROW_WINDOW> previewLengths{};
  std::array<freeink::ui::ListItem, ROW_WINDOW> rowItems;
  int windowStart = -1;
  int windowCount = 0;
  OptionPopup confirmPopup;
  bool confirmingDelete = false;
  bool initialListRender = true;
};

