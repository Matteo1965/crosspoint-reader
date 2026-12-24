#pragma once
#include <Epub.h>
#include <I18n.h>

#include <string>
#include <functional>
#include <vector>

#include "activities/UiTabListActivity.h"
#include "components/OptionPopup.h"

class EpubReaderMenuActivity final : public UiTabListActivity {
 public:
  // Menu actions available from the reader menu.
  enum class MenuAction {
    SELECT_CHAPTER,
    FOOTNOTES,
    TEXT_SETTINGS,
    BOOK_DESCRIPTION,
    BOOK_METADATA,
    NIGHT_MODE,
    FRONTLIGHT,
    BLUETOOTH,
    GO_TO_PERCENT,
    AUTO_PAGE_TURN,
    ROTATE_SCREEN,
    BOOKMARKS,
    SAVE_CLIPPING,
    VIEW_CLIPPINGS,
    TOGGLE_BOOKMARK,
    SCREENSHOT,
    DISPLAY_QR,
    GO_HOME,
    SYNC,
    DELETE_CACHE,
    DICTIONARY,
    MANUAL_DICTIONARY_SEARCH,
    DICTIONARY_SETTINGS,
    BOOK_SEARCH
  };

  struct MenuItem {
    MenuAction action;
    StrId labelId;
    const char* customLabel = nullptr;
    bool enabled = true;
  };

  static void toggleBluetooth();
  static void buildMenuItems(std::vector<MenuItem>& items, bool hasFootnotes, bool hasBookmarks, bool hasClippings);

  explicit EpubReaderMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& title,
                                  const int currentPage, const int totalPages, const int bookProgressPercent,
                                  const uint8_t currentOrientation, const bool hasFootnotes, bool hasBookmarks,
                                  bool hasClippings, bool currentPageBookmarked, MenuAction& selectedAction);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;
  bool handleHomeGesture() override;
  bool acceptsRemoteInput() const override { return routingReady(); }

 private:
  // Row storage: menuItems is at most MAX_MENU_ITEMS, so a
  // fixed-capacity array avoids any heap allocation for the row list. Labels
  // are set once in the constructor (buildMenuRowItems()); buildScreen()
  // only refreshes rows whose values reflect live state.
  static constexpr size_t MAX_MENU_ITEMS = 20;
  freeink::ui::ListItem menuRowItems[MAX_MENU_ITEMS]{};
  void buildMenuRowItems();

  enum class Tab : uint8_t { Reading = 0, Book = 1, Count = 2 };
  int listCount() const override { return static_cast<int>(activeItems().size()); }
  int tabCount() const override { return static_cast<int>(Tab::Count); }
  int activeTab() const override { return static_cast<int>(tab_); }
  const char* tabLabel(int index) const override;
  void onTabAction(int index) override;
  void stepTab(int direction) override;
  const std::vector<MenuItem>& activeItems() const;
  void splitMenuItems();
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  // Popup input runs before any button or touch handling.
  bool handleCustomInput() override;
  // Back closes on RELEASE and Confirm activates on RELEASE; everything else
  // (row navigation, page jumps) falls through to the base handler.
  bool handleButtons() override;
  // Header via GUI.drawHeader inside the safe area for the battery indicator.
  void drawChrome() override;

  void closeCancelled();

  // Fixed menu layout
  std::vector<MenuItem> menuItems;
  std::vector<MenuItem> readingItems;
  std::vector<MenuItem> bookItems;
  Tab tab_ = Tab::Reading;
  MenuAction& selectedAction;
  bool currentPageBookmarked = false;
  std::vector<std::string> dictionaryOptionLabels;
  std::vector<const char*> dictionaryOptionPointers;
  std::function<void(uint8_t)> dictionarySetter;
  uint8_t selectedDictionaryOption = 0;
  std::string dictionaryRowLabel;

  OptionPopup optionPopup;
  std::string title = "Reader Menu";
  uint8_t pendingOrientation = 0;
  uint8_t selectedPageTurnOption = 0;
  const std::vector<StrId> orientationLabels = {StrId::STR_PORTRAIT, StrId::STR_LANDSCAPE_CW, StrId::STR_INVERTED,
                                                StrId::STR_LANDSCAPE_CCW};
  const std::vector<const char*> pageTurnLabels = {I18N.get(StrId::STR_STATE_OFF), "1", "3", "6", "12"};
  int currentPage = 0;
  int totalPages = 0;
  int bookProgressPercent = 0;
};

