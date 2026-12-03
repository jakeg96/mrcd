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
#include <cstring>
#include <iterator>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/BookProgress.h"
#include "util/CoverThumbs.h"

namespace {
constexpr int kLabelGap = 12;  // "CONTINUE READING" to the cover
constexpr int kTitleGap = 16;  // cover to the title
constexpr int kCoverRadius = 12;
constexpr int kPillRadius = 10;
constexpr int kRecentTabWidth = 48;  // touch width of the RECENT edge tab
constexpr int kDotSize = 12;         // page dots (left edge)
constexpr int kDotInset = 14;        // dots and RECENT chevron sit this far in from the edge
constexpr int kTitleFont = INTER_32_FONT_ID;
constexpr int kMenuFont = INTER_36_FONT_ID;
constexpr int kStatValueFont = UI_12_FONT_ID;

void formatDuration(char* out, const size_t size, const uint32_t seconds) {
  const uint32_t minutes = seconds / 60;
  if (minutes < 60) {
    snprintf(out, size, "%u min", static_cast<unsigned>(minutes));
  } else {
    snprintf(out, size, "%uh %um", static_cast<unsigned>(minutes / 60), static_cast<unsigned>(minutes % 60));
  }
}

// 1284 -> "1,284"
void formatCount(char* out, const size_t size, const uint32_t value) {
  char digits[16];
  const int n = snprintf(digits, sizeof(digits), "%u", static_cast<unsigned>(value));
  size_t o = 0;
  for (int i = 0; i < n && o + 1 < size; ++i) {
    if (i > 0 && (n - i) % 3 == 0 && o + 1 < size) out[o++] = ',';
    if (o + 1 < size) out[o++] = digits[i];
  }
  out[o] = '\0';
}
}  // namespace

int HomeActivity::coverHeight() const {
  // 284px on an 800px portrait panel (the MRCD design); landscape keeps room for the text.
  return std::min(284, renderer.getScreenHeight() * 355 / 1000);
}

HomeActivity::Layout HomeActivity::layout() const {
  const Rect content = UITheme::getContentArea(renderer);
  const int pageHeight = renderer.getScreenHeight();
  Layout l{};

  // Reading card: label, cover, title, author, progress, centered as a block.
  l.coverH = coverHeight();
  l.coverW = l.coverH * 180 / 284;  // the design's 180x284 cover
  l.coverX = content.x + (content.width - l.coverW) / 2;
  const int labelH = renderer.getLineHeight(SMALL_FONT_ID) + kLabelGap;
  // Centred with room for two title lines, author and progress, so the cover
  // stays put while swiping between books; a third title line runs below.
  const int infoH = kTitleGap + 2 * renderer.getLineHeight(kTitleFont) + 2 + renderer.getLineHeight(UI_10_FONT_ID) +
                    10 + renderer.getLineHeight(SMALL_FONT_ID);
  const int blockH = labelH + l.coverH + infoH;
  l.labelY = std::max(60, (pageHeight - blockH) / 2);
  l.coverY = l.labelY + labelH;
  l.infoBottom = l.coverY + l.coverH + infoH + renderer.getLineHeight(kTitleFont);

  l.menuRowH = renderer.getLineHeight(kMenuFont) + 20;
  l.menuStep = l.menuRowH + 8;
  l.menuW = content.width * 5 / 8;
  l.menuX = content.x + (content.width - l.menuW) / 2;
  const int menuH = static_cast<int>(menuItems.size()) * l.menuStep - 8;
  l.menuTop = std::max(60, (pageHeight - menuH) / 2);
  return l;
}

HomeActivity::Page HomeActivity::page() const {
  if (selectorIndex < menuStart()) return Page::Reading;
  if (selectorIndex < statsIndex()) return Page::Menu;
  return Page::Stats;
}

void HomeActivity::showPage(const Page target) {
  selectorIndex = target == Page::Reading ? 0 : target == Page::Menu ? menuStart() : statsIndex();
  requestUpdate();
}

// Home shows only the most recent book that is still on the card, so stop at
// the first one found instead of checking every recent entry on the SD card.
void HomeActivity::loadRecentBooks() {
  recentBooks.clear();
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(book)) continue;
    recentBooks.push_back(book);
    break;
  }
}

// Generates the shown book's cover thumbnail if it is not cached yet.
void HomeActivity::generateCover() {
  coverPending = false;
  if (recentBooks.empty()) return;
  RecentBook& book = recentBooks[bookIndex];
  const int thumbHeight = coverHeight();
  if (book.coverBmpPath.empty() || Storage.exists(UITheme::getCoverThumbPath(book.coverBmpPath, thumbHeight).c_str())) {
    return;
  }
  const Rect popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  GUI.fillPopupProgress(renderer, popupRect, 10);
  ensureCoverThumb(book, thumbHeight);
  coverBufferBook = -1;
  requestUpdate();
}

void HomeActivity::onEnter() {
  Activity::onEnter();

  hasOpdsServers = OPDS_STORE.hasServers();

  menuItems = {HomeMenuItem::LIBRARY, HomeMenuItem::FILE_BROWSER};
  menuItems.push_back(HomeMenuItem::DICTIONARY);
  menuItems.push_back(HomeMenuItem::CALENDAR);
  menuItems.push_back(HomeMenuItem::CALCULATOR);
  menuItems.push_back(HomeMenuItem::FILE_TRANSFER);
  if (slotItem() != HomeMenuItem::NONE) menuItems.push_back(slotItem());
  menuItems.push_back(HomeMenuItem::SETTINGS_MENU);

  loadRecentBooks();
  bookIndex = 0;
  bookProgress = recentBooks.empty() ? -1 : loadBookProgress(recentBooks.front().path);
  coverPending = true;
  stats = reading_stats::load();

  selectorIndex = recentBooks.empty() ? menuStart() : 0;
  if (initialMenuItem != HomeMenuItem::NONE) {
    // File Transfer also opens the OPDS browser, so OPDS returns to File Transfer when it has no slot.
    HomeMenuItem target = initialMenuItem;
    if (target == HomeMenuItem::OPDS_BROWSER && slotItem() != HomeMenuItem::OPDS_BROWSER)
      target = HomeMenuItem::FILE_TRANSFER;
    const auto it = std::find(menuItems.begin(), menuItems.end(), target);
    selectorIndex = menuStart() + (it == menuItems.end() ? 0 : static_cast<int>(it - menuItems.begin()));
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
  coverBufferBook = bookIndex;
  return true;
}

bool HomeActivity::restoreCoverBuffer(const Layout& l) {
  if (!coverBuffer || coverBufferBook != bookIndex || coverBufferInverted != display.isInverted()) return false;
  return renderer.copyBufferToRegion(l.coverX, l.coverY, l.coverW, l.coverH, coverBuffer, coverBufferSize);
}

void HomeActivity::freeCoverBuffer() {
  free(coverBuffer);
  coverBuffer = nullptr;
  coverBufferSize = 0;
  coverBufferBook = -1;
}

void HomeActivity::activateSelection() {
  if (page() == Page::Reading) {
    if (!recentBooks.empty()) activityManager.goToReader(recentBooks[bookIndex].path);
    return;
  }
  if (page() == Page::Stats) return;
  switch (menuItems[selectorIndex - menuStart()]) {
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
    case HomeMenuItem::CALENDAR:
      activityManager.goToCalendar();
      break;
    case HomeMenuItem::CALCULATOR:
      activityManager.goToCalculator();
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

  buttonNavigator.onNext([this, count] {
    selectorIndex = ButtonNavigator::nextIndex(selectorIndex, count);
    requestUpdate();
  });
  buttonNavigator.onPrevious([this, count] {
    selectorIndex = ButtonNavigator::previousIndex(selectorIndex, count);
    requestUpdate();
  });

  // Up/down swipes move between pages; sideways swipes on the reading card
  // move through recent books.
  const auto swipe = mappedInput.wasSwipe();
  const Page current = page();
  if (swipe == MappedInputManager::SwipeDir::Up && current != Page::Stats) {
    showPage(current == Page::Reading ? Page::Menu : Page::Stats);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down && current != Page::Reading) {
    showPage(current == Page::Stats ? Page::Menu : Page::Reading);
    return;
  }
  // Swiping across the reading card opens the recent books grid.
  if (current == Page::Reading && swipe == MappedInputManager::SwipeDir::Left) {
    activityManager.goToRecent();
    return;
  }

  // Back opens the most recently read book.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && bookCount() > 0) {
    activityManager.goToReader(recentBooks[0].path);
    return;
  }

  const Layout l = layout();
  int row = -1;
  if (current == Page::Menu) {
    const auto touch = mappedInput.rowTouch(row, l.menuTop, l.menuStep, static_cast<int>(menuItems.size()), l.menuX,
                                            l.menuX + l.menuW, l.menuRowH);
    if (touch == MappedInputManager::RowTouch::Tap) {
      selectorIndex = menuStart() + row;
      haptic_feedback::touchAction();
      activateSelection();
      return;
    }
  } else if (current == Page::Reading && bookCount() > 0) {
    // The "RECENT" tab on the right edge opens the recent books grid.
    const Rect content = UITheme::getContentArea(renderer);
    const auto tab = mappedInput.rowTouch(row, l.coverY, l.coverH, 1, content.x + content.width - kRecentTabWidth);
    if (tab == MappedInputManager::RowTouch::Tap) {
      haptic_feedback::touchAction();
      activityManager.goToRecent();
      return;
    }
    const auto touch = mappedInput.rowTouch(row, l.labelY, l.infoBottom - l.labelY, 1);
    if (touch == MappedInputManager::RowTouch::Tap) {
      haptic_feedback::touchAction();
      activateSelection();
      return;
    }
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) activateSelection();
}

void HomeActivity::drawPageDots() {
  constexpr int dot = kDotSize;
  constexpr int gap = 10;
  const int x = UITheme::getContentArea(renderer).x + kDotInset;
  const int y = renderer.getScreenHeight() / 2 - (3 * dot + 2 * gap) / 2;
  const int active = static_cast<int>(page());
  for (int i = 0; i < 3; ++i) {
    const int dy = y + i * (dot + gap);
    if (i == active) {
      renderer.fillRoundedRect(x, dy, dot, dot, dot / 2, Color::Black);
    } else {
      renderer.drawRoundedRect(x, dy, dot, dot, 1, dot / 2, true);
    }
  }
}

void HomeActivity::renderReadingPage(const Layout& l) {
  const Rect content = UITheme::getContentArea(renderer);
  if (recentBooks.empty()) {
    screen_blocks::Message empty;
    empty.title = tr(STR_HOME_EMPTY);
    empty.body = tr(STR_HOME_EMPTY_DESC);
    screen_blocks::drawMessage(
        renderer,
        freeink::ui::Rect{static_cast<int16_t>(content.x), static_cast<int16_t>(content.y),
                          static_cast<int16_t>(content.width), static_cast<int16_t>(content.height)},
        empty);
    return;
  }
  const RecentBook& book = recentBooks[bookIndex];

  renderer.drawCenteredText(SMALL_FONT_ID, l.labelY, tr(STR_HOME_CONTINUE), true, EpdFontFamily::BOLD);

  // Cover: drawn from SD once, then restored from the snapshot.
  if (!restoreCoverBuffer(l)) {
    // A thumbnail that is not 3:5 is narrower or shorter than the slot: sit it
    // on the slot's bottom edge, centred, so the title gap stays the same,
    // and round the art itself rather than the empty slot.
    Rect art{l.coverX, l.coverY, l.coverW, l.coverH};
    bool drawn = false;
    if (!book.coverBmpPath.empty()) {
      HalFile file;
      const std::string thumb = UITheme::getCoverThumbPath(book.coverBmpPath, coverHeight());
      if (Storage.openFileForRead("HOME", thumb, file)) {
        Bitmap bitmap(file);
        if (bitmap.parseHeaders() == BmpReaderError::Ok) {
          const int w = std::clamp(static_cast<int>(bitmap.getWidth()), 1, l.coverW);
          const int h = std::clamp(static_cast<int>(bitmap.getHeight()), 1, l.coverH);
          art = Rect{l.coverX + (l.coverW - w) / 2, l.coverY + l.coverH - h, w, h};
          drawn = BaseTheme::drawCoverThumbFill(renderer, bitmap, art);
          if (!drawn) art = Rect{l.coverX, l.coverY, l.coverW, l.coverH};
        }
        file.close();
      }
    }
    if (!drawn) renderer.fillRectDither(l.coverX, l.coverY, l.coverW, l.coverH, Color::LightGray);
    renderer.maskRoundedRectOutsideCorners(art.x, art.y, art.width, art.height, kCoverRadius);
    if (!coverPending) storeCoverBuffer(l);
  }

  // "RECENT" written down the right edge with a chevron: swipe or tap to open
  // the recent books grid.
  if (bookCount() > 0) {
    const int lh = renderer.getLineHeight(SMALL_FONT_ID);
    const int textW = renderer.getTextWidth(SMALL_FONT_ID, tr(STR_HOME_RECENT), EpdFontFamily::BOLD);
    // Mirrors the page dots on the left edge: same inset, same vertical centre.
    const int chevronCx = content.x + content.width - kDotInset - kDotSize / 2;
    const int tipX = chevronCx + 3;
    const int cy = renderer.getScreenHeight() / 2;
    // Rotated text runs up the screen from its start point, so start below
    // the middle to center it; the column sits just left of the chevron.
    renderer.drawTextRotated90CW(SMALL_FONT_ID, tipX - 6 - 8 - lh, cy + textW / 2, tr(STR_HOME_RECENT), true,
                                 EpdFontFamily::BOLD);
    renderer.drawLine(tipX - 6, cy - 6, tipX, cy, 2, true);
    renderer.drawLine(tipX, cy, tipX - 6, cy + 6, 2, true);
  }

  int y = l.coverY + l.coverH + kTitleGap;
  const int titleLh = renderer.getLineHeight(kTitleFont);
  for (const auto& line : renderer.wrappedText(kTitleFont, book.title.c_str(), content.width * 2 / 3, 3)) {
    renderer.drawCenteredText(kTitleFont, y, line.c_str());
    y += titleLh;
  }
  if (!book.author.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, y + 2, book.author.c_str());
    y += 2 + renderer.getLineHeight(UI_10_FONT_ID);
  }
  if (bookProgress >= 0) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", bookProgress);
    renderer.drawCenteredText(SMALL_FONT_ID, y + 10, percent, true, EpdFontFamily::BOLD);
  }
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
      case HomeMenuItem::CALENDAR:
        label = tr(STR_CALENDAR);
        break;
      case HomeMenuItem::CALCULATOR:
        label = tr(STR_CALCULATOR);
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
    const bool selected = !mappedInput.hasTouch() && selectorIndex == menuStart() + static_cast<int>(i);
    if (selected) renderer.fillRoundedRect(l.menuX, rowY, l.menuW, l.menuRowH, kPillRadius, Color::Black);
    renderer.drawCenteredText(kMenuFont, rowY + (l.menuRowH - lh) / 2, label, !selected);
  }
}

void HomeActivity::renderStatsPage() {
  char streak[8];
  char week[16];
  char books[8];
  char average[16];
  char pages[16];
  snprintf(streak, sizeof(streak), "%u", static_cast<unsigned>(stats.streakDays));
  formatDuration(week, sizeof(week), stats.weekSeconds);
  snprintf(books, sizeof(books), "%u", static_cast<unsigned>(stats.booksThisYear));
  formatDuration(average, sizeof(average), stats.averageSessionSeconds);
  formatCount(pages, sizeof(pages), stats.pagesTurned);

  struct Row {
    const char* value;
    const char* label;
  };
  const Row rows[] = {{week, tr(STR_STATS_WEEK)},
                      {books, tr(STR_STATS_BOOKS_YEAR)},
                      {average, tr(STR_STATS_AVERAGE)},
                      {pages, tr(STR_STATS_PAGES)}};

  // Streak status under the caption, wrapped to a narrow centred column.
  // Read today: the streak grows tomorrow. Not yet: a nudge to read.
  char doneText[64];
  snprintf(doneText, sizeof(doneText), tr(STR_STATS_STREAK_DONE), static_cast<unsigned>(stats.streakDays) + 1);
  const char* status = stats.clockSet ? (stats.readToday ? doneText : tr(STR_STATS_STREAK_CONTINUE)) : "";
  constexpr int kMaxStatusLines = 3;
  char statusLines[kMaxStatusLines][64] = {};
  int statusLineCount = 0;
  {
    const int maxW = renderer.getScreenWidth() * 6 / 10;
    const char* p = status;
    while (*p && statusLineCount < kMaxStatusLines) {
      char* line = statusLines[statusLineCount];
      size_t len = 0;
      // Add words while the line still fits; a lone over-wide word goes on anyway.
      while (*p) {
        const char* end = strchr(p, ' ');
        if (!end) end = p + strlen(p);
        const size_t wordLen = static_cast<size_t>(end - p);
        const size_t start = len > 0 ? len + 1 : 0;
        if (start + wordLen >= sizeof(statusLines[0])) break;
        char trial[sizeof(statusLines[0])];
        memcpy(trial, line, len);
        if (len > 0) trial[len] = ' ';
        memcpy(trial + start, p, wordLen);
        trial[start + wordLen] = '\0';
        if (len > 0 && renderer.getTextWidth(SMALL_FONT_ID, trial, EpdFontFamily::BOLD) > maxW) break;
        memcpy(line, trial, start + wordLen + 1);
        len = start + wordLen;
        p = end;
        while (*p == ' ') ++p;
      }
      ++statusLineCount;
    }
  }

  const int bigH = renderer.getLineHeight(STREAK_DIGITS_FONT_ID);
  const int captionH = renderer.getLineHeight(UI_12_FONT_ID);
  const int valueH = renderer.getLineHeight(kStatValueFont);
  const int labelH = renderer.getLineHeight(SMALL_FONT_ID);
  // Gaps from the Stats design: 14 above the streak status, 48 between the
  // streak and the figures, 20 between figures.
  constexpr int kStatusGap = 14;
  constexpr int kBlockGap = 48;
  constexpr int kRowGap = 20;
  const int statusH = statusLineCount > 0 ? kStatusGap + statusLineCount * labelH : 0;
  const int rowH = valueH + labelH + kRowGap;
  const int blockH = bigH + captionH + statusH + kBlockGap + static_cast<int>(std::size(rows)) * rowH - kRowGap;
  int y = std::max(60, (renderer.getScreenHeight() - blockH) / 2);

  renderer.drawCenteredText(STREAK_DIGITS_FONT_ID, y, streak);
  y += bigH;
  renderer.drawCenteredText(UI_12_FONT_ID, y, tr(STR_STATS_STREAK), true, EpdFontFamily::BOLD);
  y += captionH;
  if (statusLineCount > 0) {
    y += kStatusGap;
    for (int i = 0; i < statusLineCount; ++i) {
      renderer.drawCenteredText(SMALL_FONT_ID, y, statusLines[i], true, EpdFontFamily::BOLD);
      y += labelH;
    }
  }
  y += kBlockGap;
  for (const Row& row : rows) {
    renderer.drawCenteredText(kStatValueFont, y, row.value, true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(SMALL_FONT_ID, y + valueH, row.label);
    y += rowH;
  }
}

void HomeActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Layout l = layout();

  renderer.clearScreen();
  // Status line only (clock, battery); Home is the stack root, so no back button.
  const Rect status{0, metrics.topPadding, renderer.getScreenWidth(), metrics.homeTopPadding - metrics.topPadding};
  GUI.drawHeader(renderer, status, nullptr, nullptr, false);

  switch (page()) {
    case Page::Reading:
      renderReadingPage(l);
      break;
    case Page::Menu:
      renderMenuPage(l);
      break;
    case Page::Stats:
      renderStatsPage();
      break;
  }
  drawPageDots();

  const auto labels = mappedInput.mapLabels(recentBooks.empty() ? "" : tr(STR_RESUME), tr(STR_SELECT), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  firstRenderDone = true;

  if (coverPending && page() == Page::Reading) generateCover();
}
