#pragma once
#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "util/ButtonNavigator.h"

// Two-page home. Page 0 shows the current book (cover, title, progress) and
// up to three recent titles; page 1 is the main menu. One flat selector runs
// across both pages: books first, then menu items.
class HomeActivity final : public Activity {
  ButtonNavigator buttonNavigator;
  int selectorIndex = 0;
  bool recentsLoading = false;
  bool recentsLoaded = false;
  bool firstRenderDone = false;
  bool hasOpdsServers = false;
  bool hasPlugins = false;
  // Extra menu slot: Plugins while the plugin system is enabled, otherwise
  // OPDS when a server is configured. NONE hides the slot.
  HomeMenuItem slotItem() const {
    if (hasPlugins) return HomeMenuItem::PLUGINS;
    return hasOpdsServers ? HomeMenuItem::OPDS_BROWSER : HomeMenuItem::NONE;
  }
  int continueReadingProgress = -1;
  bool coverRendered = false;
  uint8_t* coverBuffer = nullptr;  // snapshot of the drawn cover, so redraws skip the SD read
  size_t coverBufferSize = 0;
  bool coverBufferInverted = false;  // night mode stores images pre-inverted
  std::vector<RecentBook> recentBooks;
  std::vector<HomeMenuItem> menuItems;
  const HomeMenuItem initialMenuItem;
  const bool cleanInitialRefresh;

  // Screen positions shared by render() and touch handling.
  struct Layout {
    int coverX, coverY, coverW, coverH;
    int infoBottom;  // bottom of title/author/progress block
    int recentTop, recentStep;
    int menuTop, menuStep, menuRowH, menuX, menuW;
  };
  Layout layout() const;
  int coverHeight() const;
  int recentRowCount() const { return recentBooks.empty() ? 0 : static_cast<int>(recentBooks.size()) - 1; }
  int bookCount() const { return static_cast<int>(recentBooks.size()); }
  int itemCount() const { return bookCount() + static_cast<int>(menuItems.size()); }
  bool onMenuPage() const { return selectorIndex >= bookCount(); }

  void activateSelection();
  void renderReadingPage(const Layout& l);
  void renderMenuPage(const Layout& l);
  void drawPageDots();
  bool storeCoverBuffer(const Layout& l);
  bool restoreCoverBuffer(const Layout& l);
  void freeCoverBuffer();
  void loadRecentBooks();
  void loadCurrentCover();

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
