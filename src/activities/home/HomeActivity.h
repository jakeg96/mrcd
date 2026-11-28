#pragma once
#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "stats/ReadingStats.h"
#include "util/ButtonNavigator.h"

// Three vertical pages: the reading card (swipe sideways through recent
// books), the main menu, and reading stats. One flat selector runs across
// them: the book card, then the menu items, then the stats page.
class HomeActivity final : public Activity {
  enum class Page : uint8_t { Reading, Menu, Stats };

  ButtonNavigator buttonNavigator;
  int selectorIndex = 0;
  int bookIndex = 0;  // recent book shown on the reading card
  bool firstRenderDone = false;
  bool hasOpdsServers = false;
  bool hasPlugins = false;
  // Extra menu slot: Plugins while the plugin system is enabled, otherwise
  // OPDS when a server is configured. NONE hides the slot.
  HomeMenuItem slotItem() const {
    if (hasPlugins) return HomeMenuItem::PLUGINS;
    return hasOpdsServers ? HomeMenuItem::OPDS_BROWSER : HomeMenuItem::NONE;
  }
  int bookProgress = -1;  // percent read of recentBooks[bookIndex]
  // Snapshot of the drawn cover, so redraws skip the SD read. Tied to the
  // book and night-mode polarity it was taken for.
  uint8_t* coverBuffer = nullptr;
  size_t coverBufferSize = 0;
  int coverBufferBook = -1;
  bool coverBufferInverted = false;
  bool coverPending = false;  // the shown book's thumbnail still needs generating
  std::vector<RecentBook> recentBooks;
  std::vector<HomeMenuItem> menuItems;
  reading_stats::Summary stats;
  const HomeMenuItem initialMenuItem;
  const bool cleanInitialRefresh;

  // Screen positions shared by render() and touch handling.
  struct Layout {
    int labelY;
    int coverX, coverY, coverW, coverH;
    int infoBottom;
    int menuTop, menuStep, menuRowH, menuX, menuW;
  };
  Layout layout() const;
  int coverHeight() const;
  int bookCount() const { return static_cast<int>(recentBooks.size()); }
  static int menuStart() { return 1; }
  int statsIndex() const { return menuStart() + static_cast<int>(menuItems.size()); }
  int itemCount() const { return statsIndex() + 1; }
  Page page() const;
  void showPage(Page target);
  void showBook(int index);

  void activateSelection();
  void renderReadingPage(const Layout& l);
  void renderMenuPage(const Layout& l);
  void renderStatsPage();
  void drawPageDots();
  bool storeCoverBuffer(const Layout& l);
  bool restoreCoverBuffer(const Layout& l);
  void freeCoverBuffer();
  void loadRecentBooks();
  void generateCover();

 public:
  explicit HomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                        HomeMenuItem initialMenuItemValue = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput),
        initialMenuItem(initialMenuItemValue),
        cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }
};
