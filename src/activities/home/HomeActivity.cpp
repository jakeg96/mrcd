#include "HomeActivity.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/BookProgress.h"

namespace {
constexpr int kMaxBooks = 4;  // current book + three recent titles
constexpr int kCoverGap = 4;  // space between the cover art and its frame
constexpr int kCoverRadius = 8;
constexpr int kPillRadius = 10;
constexpr int kTitleFont = NOTOSANS_18_FONT_ID;
constexpr int kRecentFont = NOTOSANS_14_FONT_ID;
constexpr int kMenuFont = NOTOSANS_18_FONT_ID;
}  // namespace

int HomeActivity::coverHeight() const {
  // Portrait panels get a large cover; landscape keeps room for the text.
  return std::min(260, renderer.getScreenHeight() / 3);
}

HomeActivity::Layout HomeActivity::layout() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  const int pageHeight = renderer.getScreenHeight();
  Layout l{};

  l.coverH = coverHeight();
  l.coverW = l.coverH * 3 / 5;
  l.coverX = content.x + (content.width - l.coverW) / 2;
  l.coverY = metrics.homeTopPadding + kCoverGap;

  const int titleLh = renderer.getLineHeight(kTitleFont);
  int y = l.coverY + l.coverH + kCoverGap + 16;
  if (!recentBooks.empty()) {
    const auto lines = renderer.wrappedText(kTitleFont, recentBooks[0].title.c_str(), content.width - 60, 2);
    y += static_cast<int>(lines.size()) * titleLh;
    if (!recentBooks[0].author.empty()) y += renderer.getLineHeight(UI_10_FONT_ID);
    if (continueReadingProgress >= 0) y += renderer.getLineHeight(SMALL_FONT_ID) + 6;
  }
  l.infoBottom = y;

  // Recent titles sit at the bottom, just above the chevron.
  l.recentStep = renderer.getLineHeight(kRecentFont) + 12;
  const int recentBottom = pageHeight - 56;
  l.recentTop =
      std::max(y + 36 + renderer.getLineHeight(SMALL_FONT_ID), recentBottom - recentRowCount() * l.recentStep);

  l.menuRowH = renderer.getLineHeight(kMenuFont) + 20;
  l.menuStep = l.menuRowH + 8;
  l.menuW = content.width * 5 / 8;
  l.menuX = content.x + (content.width - l.menuW) / 2;
  const int blockH = static_cast<int>(menuItems.size()) * l.menuStep - 8;
  l.menuTop = std::max(metrics.homeTopPadding, (pageHeight - blockH) / 2);
  return l;
}

void HomeActivity::loadRecentBooks() {
  recentBooks.clear();
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (static_cast<int>(recentBooks.size()) >= kMaxBooks) break;
    if (RecentBooksStore::isMissing(book)) continue;
    recentBooks.push_back(book);
  }
}

// Generates the current book's cover thumbnail if it is not cached yet.
void HomeActivity::loadCurrentCover() {
  recentsLoading = true;
  if (!recentBooks.empty()) {
    RecentBook& book = recentBooks.front();
    const int thumbHeight = coverHeight();
    if (!book.coverBmpPath.empty() &&
        !Storage.exists(UITheme::getCoverThumbPath(book.coverBmpPath, thumbHeight).c_str())) {
      const Rect popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
      GUI.fillPopupProgress(renderer, popupRect, 10);
      bool success = false;
      if (FsHelpers::hasReflowableBookExtension(book.path)) {
        Epub epub(book.path, "/.crosspoint");
        // Without a book cache there is no cached metadata, so read the cover from the EPUB.
        success =
            epub.load(false, true) ? epub.generateThumbBmp(thumbHeight) : epub.generateThumbBmpFromSource(thumbHeight);
      } else if (FsHelpers::hasXtcExtension(book.path)) {
        Xtc xtc(book.path, "/.crosspoint");
        success = xtc.load() && xtc.generateThumbBmp(thumbHeight);
      }
      if (!success) {
        RECENT_BOOKS.updateBook(book.path, book.title, book.author, "");
        book.coverBmpPath = "";
      }
      coverRendered = false;
      requestUpdate();
    }
  }
  recentsLoaded = true;
  recentsLoading = false;
}

void HomeActivity::onEnter() {
  Activity::onEnter();

  hasOpdsServers = OPDS_STORE.hasServers();
  // Plugin System is the global opt-in; once enabled, Plugins is listed even
  // with no SD plugins so Plugin Hub can be installed from inside it.
  hasPlugins = SETTINGS.pluginsEnabled != 0;

  menuItems = {HomeMenuItem::LIBRARY, HomeMenuItem::FILE_BROWSER};
  if (SETTINGS.dictionaryName[0] != '\0') menuItems.push_back(HomeMenuItem::DICTIONARY);
  menuItems.push_back(HomeMenuItem::FILE_TRANSFER);
  if (slotItem() != HomeMenuItem::NONE) menuItems.push_back(slotItem());
  menuItems.push_back(HomeMenuItem::SETTINGS_MENU);

  loadRecentBooks();
  if (!recentBooks.empty()) continueReadingProgress = loadBookProgress(recentBooks.front().path);

  selectorIndex = 0;
  if (initialMenuItem != HomeMenuItem::NONE) {
    // File Transfer also opens the OPDS browser, so OPDS returns to File Transfer when it has no slot.
    HomeMenuItem target = initialMenuItem;
    if (target == HomeMenuItem::OPDS_BROWSER && slotItem() != HomeMenuItem::OPDS_BROWSER)
      target = HomeMenuItem::FILE_TRANSFER;
    const auto it = std::find(menuItems.begin(), menuItems.end(), target);
    selectorIndex = bookCount() + (it == menuItems.end() ? 0 : static_cast<int>(it - menuItems.begin()));
  }

  requestUpdate();
}

void HomeActivity::onExit() {
  Activity::onExit();
  freeCoverBuffer();
}

bool HomeActivity::storeCoverBuffer(const Layout& l) {
  freeCoverBuffer();
  const size_t needed = renderer.getRegionByteSize(l.coverX, l.coverY, l.coverW, l.coverH);
  if (needed == 0) return false;
  coverBuffer = static_cast<uint8_t*>(malloc(needed));
  if (!coverBuffer) {
    LOG_ERR("HOME", "OOM: cover buffer (%u bytes)", static_cast<unsigned>(needed));
    return false;
  }
  coverBufferSize = needed;
  coverBufferInverted = display.isInverted();
  if (!renderer.copyRegionToBuffer(l.coverX, l.coverY, l.coverW, l.coverH, coverBuffer, coverBufferSize)) {
    freeCoverBuffer();
    return false;
  }
  return true;
}

bool HomeActivity::restoreCoverBuffer(const Layout& l) {
  if (!coverBuffer) return false;
  return renderer.copyBufferToRegion(l.coverX, l.coverY, l.coverW, l.coverH, coverBuffer, coverBufferSize);
}

void HomeActivity::freeCoverBuffer() {
  free(coverBuffer);
  coverBuffer = nullptr;
  coverBufferSize = 0;
}

void HomeActivity::activateSelection() {
  if (selectorIndex < bookCount()) {
    activityManager.goToReader(recentBooks[selectorIndex].path);
    return;
  }
  switch (menuItems[selectorIndex - bookCount()]) {
    case HomeMenuItem::LIBRARY:
      activityManager.goToLibrary();
      break;
    case HomeMenuItem::FILE_BROWSER:
      activityManager.goToFileBrowser();
      break;
    case HomeMenuItem::FILE_TRANSFER:
      activityManager.goToFileTransfer();
      break;
    case HomeMenuItem::DICTIONARY:
      activityManager.goToDictionary();
      break;
    case HomeMenuItem::PLUGINS:
      activityManager.goToPlugins();
      break;
    case HomeMenuItem::OPDS_BROWSER:
      activityManager.goToBrowser();
      break;
    case HomeMenuItem::SETTINGS_MENU:
      activityManager.goToSettings();
      break;
    default:
      break;
  }
}

void HomeActivity::loop() {
  const int count = itemCount();
  if (count == 0) return;

  buttonNavigator.onNext([this, count] {
    selectorIndex = ButtonNavigator::nextIndex(selectorIndex, count);
    requestUpdate();
  });
  buttonNavigator.onPrevious([this, count] {
    selectorIndex = ButtonNavigator::previousIndex(selectorIndex, count);
    requestUpdate();
  });

  // Swipes flip between the reading page and the menu page.
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up && !onMenuPage()) {
    selectorIndex = bookCount();
    requestUpdate();
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down && onMenuPage() && bookCount() > 0) {
    selectorIndex = 0;
    requestUpdate();
    return;
  }

  // Back opens the most recently read book.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && bookCount() > 0) {
    activityManager.goToReader(recentBooks[0].path);
    return;
  }

  const Layout l = layout();
  const auto handleTouch = [this](const MappedInputManager::RowTouch touch, const int index) {
    if (touch == MappedInputManager::RowTouch::Down) {
      if (selectorIndex != index) {
        selectorIndex = index;
        requestUpdate();
      }
      return;
    }
    selectorIndex = index;
    haptic_feedback::touchAction();
    activateSelection();
  };
  int row = -1;
  if (onMenuPage()) {
    const auto touch = mappedInput.rowTouch(row, l.menuTop, l.menuStep, static_cast<int>(menuItems.size()), l.menuX,
                                            l.menuX + l.menuW, l.menuRowH);
    if (touch != MappedInputManager::RowTouch::None) {
      handleTouch(touch, bookCount() + row);
      return;
    }
  } else {
    const auto bookTouch = mappedInput.rowTouch(row, l.coverY, l.infoBottom - l.coverY, 1);
    if (bookTouch != MappedInputManager::RowTouch::None) {
      handleTouch(bookTouch, 0);
      return;
    }
    const auto recentTouch = mappedInput.rowTouch(row, l.recentTop, l.recentStep, recentRowCount());
    if (recentTouch != MappedInputManager::RowTouch::None) {
      handleTouch(recentTouch, 1 + row);
      return;
    }
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) activateSelection();
}

void HomeActivity::drawPageDots() {
  if (bookCount() == 0) return;
  constexpr int dot = 12;
  constexpr int gap = 10;
  const int x = UITheme::getContentArea(renderer).x + 14;
  const int y = renderer.getScreenHeight() / 2 - dot - gap / 2;
  for (int page = 0; page < 2; ++page) {
    const int dy = y + page * (dot + gap);
    if (page == (onMenuPage() ? 1 : 0)) {
      renderer.fillRoundedRect(x, dy, dot, dot, dot / 2, Color::Black);
    } else {
      renderer.drawRoundedRect(x, dy, dot, dot, 1, dot / 2, true);
    }
  }
}

void HomeActivity::renderReadingPage(const Layout& l) {
  const Rect content = UITheme::getContentArea(renderer);
  const RecentBook& book = recentBooks.front();

  // Cover: drawn from SD once, then restored from the snapshot. The frame sits
  // outside the snapshot so selection changes only redraw the frame.
  if (coverBuffer && coverBufferInverted != display.isInverted()) {
    freeCoverBuffer();
    coverRendered = false;
  }
  if (!(coverRendered && restoreCoverBuffer(l))) {
    bool drawn = false;
    if (!book.coverBmpPath.empty()) {
      HalFile file;
      const std::string thumb = UITheme::getCoverThumbPath(book.coverBmpPath, coverHeight());
      if (Storage.openFileForRead("HOME", thumb, file)) {
        Bitmap bitmap(file);
        if (bitmap.parseHeaders() == BmpReaderError::Ok) {
          drawn = BaseTheme::drawCoverThumbFill(renderer, bitmap, Rect{l.coverX, l.coverY, l.coverW, l.coverH});
        }
        file.close();
      }
    }
    if (!drawn) renderer.fillRectDither(l.coverX, l.coverY, l.coverW, l.coverH, Color::LightGray);
    renderer.maskRoundedRectOutsideCorners(l.coverX, l.coverY, l.coverW, l.coverH, kCoverRadius - kCoverGap);
    coverRendered = recentsLoaded && storeCoverBuffer(l);
  }
  // Touch boards keep the bold frame; button boards use it to show selection.
  const bool coverSelected = mappedInput.hasTouch() || selectorIndex == 0;
  renderer.drawRoundedRect(l.coverX - kCoverGap, l.coverY - kCoverGap, l.coverW + 2 * kCoverGap,
                           l.coverH + 2 * kCoverGap, coverSelected ? 3 : 1, kCoverRadius, true);

  // Title, author, progress.
  int y = l.coverY + l.coverH + kCoverGap + 16;
  const int titleLh = renderer.getLineHeight(kTitleFont);
  for (const auto& line : renderer.wrappedText(kTitleFont, book.title.c_str(), content.width - 60, 2)) {
    renderer.drawCenteredText(kTitleFont, y, line.c_str());
    y += titleLh;
  }
  if (!book.author.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, book.author.c_str());
    y += renderer.getLineHeight(UI_10_FONT_ID);
  }
  if (continueReadingProgress >= 0) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", continueReadingProgress);
    renderer.drawCenteredText(SMALL_FONT_ID, y + 6, percent, true, EpdFontFamily::BOLD);
  }

  // Recent titles.
  if (recentRowCount() > 0) {
    renderer.drawCenteredText(SMALL_FONT_ID, l.recentTop - renderer.getLineHeight(SMALL_FONT_ID) - 8,
                              tr(STR_HOME_RECENT), true, EpdFontFamily::BOLD);
    const int maxWidth = content.width - 80;
    const int recentLh = renderer.getLineHeight(kRecentFont);
    for (int i = 0; i < recentRowCount(); ++i) {
      const int rowY = l.recentTop + i * l.recentStep;
      if (rowY + l.recentStep > renderer.getScreenHeight() - 40) break;
      const std::string title = renderer.truncatedText(kRecentFont, recentBooks[i + 1].title.c_str(), maxWidth);
      const bool selected = !mappedInput.hasTouch() && selectorIndex == i + 1;
      if (selected) {
        const int w = renderer.getTextWidth(kRecentFont, title.c_str()) + 32;
        renderer.fillRoundedRect(content.x + (content.width - w) / 2, rowY - 6, w, recentLh + 12, kPillRadius,
                                 Color::Black);
      }
      renderer.drawCenteredText(kRecentFont, rowY, title.c_str(), !selected);
    }
  }

  // Chevron hinting at the menu page below.
  const int cx = content.x + content.width / 2;
  const int cy = renderer.getScreenHeight() - 30;
  renderer.drawLine(cx - 8, cy - 4, cx, cy + 4, 2, true);
  renderer.drawLine(cx, cy + 4, cx + 8, cy - 4, 2, true);
}

void HomeActivity::renderMenuPage(const Layout& l) {
  const int lh = renderer.getLineHeight(kMenuFont);
  for (size_t i = 0; i < menuItems.size(); ++i) {
    const char* label = "";
    switch (menuItems[i]) {
      case HomeMenuItem::LIBRARY:
        label = tr(STR_LIBRARY);
        break;
      case HomeMenuItem::FILE_BROWSER:
        label = tr(STR_HOME_FILES);
        break;
      case HomeMenuItem::FILE_TRANSFER:
        label = tr(STR_HOME_TRANSFER);
        break;
      case HomeMenuItem::DICTIONARY:
        label = tr(STR_DICTIONARY);
        break;
      case HomeMenuItem::PLUGINS:
        label = tr(STR_PLUGINS);
        break;
      case HomeMenuItem::OPDS_BROWSER:
        label = tr(STR_OPDS_BROWSER);
        break;
      case HomeMenuItem::SETTINGS_MENU:
        label = tr(STR_SETTINGS_TITLE);
        break;
      default:
        break;
    }
    const int rowY = l.menuTop + static_cast<int>(i) * l.menuStep;
    const bool selected = !mappedInput.hasTouch() && selectorIndex == bookCount() + static_cast<int>(i);
    if (selected) renderer.fillRoundedRect(l.menuX, rowY, l.menuW, l.menuRowH, kPillRadius, Color::Black);
    renderer.drawCenteredText(kMenuFont, rowY + (l.menuRowH - lh) / 2, label, !selected);
  }
}

void HomeActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Layout l = layout();

  renderer.clearScreen();
  // Status line only (clock, battery); Home is the stack root, so no back button.
  const Rect status{0, metrics.topPadding, renderer.getScreenWidth(), metrics.homeTopPadding - metrics.topPadding};
  GUI.drawHeader(renderer, status, nullptr, nullptr, false);

  if (onMenuPage()) {
    renderMenuPage(l);
  } else {
    renderReadingPage(l);
  }
  drawPageDots();

  const auto labels = mappedInput.mapLabels(recentBooks.empty() ? "" : tr(STR_RESUME), tr(STR_SELECT), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  firstRenderDone = true;

  if (!recentsLoaded && !recentsLoading) loadCurrentCover();
}
