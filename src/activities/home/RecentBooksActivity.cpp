#include "RecentBooksActivity.h"

#include <Bitmap.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/BookCacheUtils.h"
#include "util/BookProgress.h"
#include "util/CoverThumbs.h"

namespace {
constexpr int kSide = 24;
constexpr int kGap = 14;
constexpr int kCoverRadius = 6;
}  // namespace

int RecentBooksActivity::coverHeight() const {
  const Rect content = UITheme::getContentArea(renderer);
  const int cellW = (content.width - 2 * kSide - (kColumns - 1) * kGap) / kColumns;
  return cellW * 5 / 3;
}

RecentBooksActivity::Cell RecentBooksActivity::cellFor(const int index) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  const int cellW = (content.width - 2 * kSide - (kColumns - 1) * kGap) / kColumns;
  const int coverH = coverHeight();
  const int captionH = renderer.getLineHeight(SMALL_FONT_ID) * 2 + 10;
  // Two rows spread down the space below the header: the leftover height is
  // shared equally above, between and below the rows, instead of a tight
  // 14px between them and wide empty bands at the top and bottom.
  const int headerBottom = metrics.topPadding + metrics.headerHeight;
  const int areaBottom = renderer.getScreenHeight() - (mappedInput.hasTouch() ? 0 : metrics.buttonHintsHeight);
  const int tileH = coverH + captionH;
  const int space = std::max(kGap, (areaBottom - headerBottom - 2 * tileH) / 3);
  const int top = headerBottom + space;
  return Cell{content.x + kSide + (index % kColumns) * (cellW + kGap), top + (index / kColumns) * (tileH + space),
              cellW, coverH};
}

int RecentBooksActivity::indexAt(const int x, const int y) const {
  for (int i = 0; i < static_cast<int>(books.size()); ++i) {
    const Cell c = cellFor(i);
    const int bottom = c.y + c.coverH + renderer.getLineHeight(SMALL_FONT_ID) * 2 + 10;
    if (x >= c.x && x < c.x + c.w && y >= c.y && y < bottom) return i;
  }
  return -1;
}

void RecentBooksActivity::onEnter() {
  Activity::onEnter();
  loadBooks();
  requestUpdate();
}

void RecentBooksActivity::loadBooks() {
  books.clear();
  progress.clear();
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (static_cast<int>(books.size()) >= kMaxBooks) break;
    if (RecentBooksStore::isMissing(book)) continue;
    books.push_back(book);
    progress.push_back(loadBookProgress(book.path));
  }
  selected = std::min(selected, std::max(0, static_cast<int>(books.size()) - 1));
}

// Long-press menu, as the Library's Recent shelf had: Open, Remove from Recents, Delete.
void RecentBooksActivity::showOptions(const int index) {
  if (index < 0 || index >= static_cast<int>(books.size())) return;
  const RecentBook book = books[index];
  const char* OPTIONS[] = {tr(STR_OPEN), tr(STR_REMOVE_FROM_RECENTS), tr(STR_DELETE)};
  optionPopup.show(tr(STR_HOME_RECENT_TITLE), book.title.c_str(), OPTIONS, 3, 0, [this, book](const int choice) {
    if (choice == 0) {
      activityManager.goToReader(book.path);
    } else if (choice == 1) {
      promptRemove(book);
    } else if (choice == 2) {
      promptDelete(book);
    }
  });
  requestUpdate();
}

void RecentBooksActivity::promptRemove(const RecentBook& book) {
  auto confirmation =
      makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_REMOVE_FROM_RECENTS), book.title);
  if (!confirmation) {
    LOG_ERR("RCT", "OOM: recent removal confirmation");
    return;
  }
  const std::string path = book.path;
  startActivityForResult(std::move(confirmation), [this, path](const ActivityResult& result) {
    if (!result.isCancelled && RECENT_BOOKS.removeByPath(path)) loadBooks();  // removeByPath saves
    requestUpdate(true);
  });
}

void RecentBooksActivity::promptDelete(const RecentBook& book) {
  auto confirmation =
      makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE_ITEM_CONFIRM), book.title);
  if (!confirmation) {
    LOG_ERR("RCT", "OOM: delete confirmation");
    return;
  }
  const std::string path = book.path;
  startActivityForResult(std::move(confirmation), [this, path](const ActivityResult& result) {
    if (!result.isCancelled) {
      if (!removeBookFile(path)) LOG_ERR("RCT", "cannot delete %s", path.c_str());
      RECENT_BOOKS.removeByPath(path);
      library::markLibraryIndexDirty();  // the Library rebuilds on its next visit
      loadBooks();
    }
    requestUpdate(true);
  });
}

void RecentBooksActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome();
    return;
  }
  const int count = static_cast<int>(books.size());
  if (count == 0) return;
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, kLongPressMs)) {
    showOptions(selected);
    return;
  }
  buttonNavigator.onNext([this, count] {
    selected = ButtonNavigator::nextIndex(selected, count);
    requestUpdate();
  });
  buttonNavigator.onPrevious([this, count] {
    selected = ButtonNavigator::previousIndex(selected, count);
    requestUpdate();
  });
  if (mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Right) {
    onGoHome();  // swiping back the way we came
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenLongPress(x, y)) {
    const int index = indexAt(x, y);
    if (index >= 0) {
      haptic_feedback::touchAction(true);
      selected = index;
      showOptions(index);
    }
    return;
  }
  if (mappedInput.wasScreenTapped(x, y)) {
    const int index = indexAt(x, y);
    if (index >= 0) {
      haptic_feedback::touchAction();
      activityManager.goToReader(books[index].path);
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) activityManager.goToReader(books[selected].path);
}

void RecentBooksActivity::render(RenderLock&&) {
  // The menu draws over the grid already on screen.
  if (optionPopup.processRender(renderer, mappedInput)) return;
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_HOME_RECENT_TITLE), nullptr, false);  // opened from Home: no back chevron

  if (books.empty()) {
    screen_blocks::Message empty;
    empty.title = tr(STR_HOME_EMPTY);
    empty.body = tr(STR_HOME_EMPTY_DESC);
    screen_blocks::drawMessage(
        renderer,
        freeink::ui::Rect{0, static_cast<int16_t>(metrics.topPadding + metrics.headerHeight),
                          static_cast<int16_t>(renderer.getScreenWidth()),
                          static_cast<int16_t>(renderer.getScreenHeight() - metrics.topPadding - metrics.headerHeight)},
        empty);
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  const int thumbH = coverHeight();
  const int lh = renderer.getLineHeight(SMALL_FONT_ID);
  for (int i = 0; i < static_cast<int>(books.size()); ++i) {
    const Cell c = cellFor(i);
    const RecentBook& book = books[i];
    // The cover's own rect: thumbnails keep their aspect, so one that is not
    // 3:5 is narrower or shorter than the slot. Sit it on the slot's bottom
    // edge, centred, so every cover meets its caption on the same line, and
    // round and outline the art itself rather than the empty slot.
    Rect art{c.x, c.y, c.w, c.coverH};
    bool drawn = false;
    if (!book.coverBmpPath.empty()) {
      HalFile file;
      if (Storage.openFileForRead("RECENT", UITheme::getCoverThumbPath(book.coverBmpPath, thumbH), file)) {
        Bitmap bitmap(file);
        if (bitmap.parseHeaders() == BmpReaderError::Ok) {
          const int w = std::clamp(static_cast<int>(bitmap.getWidth()), 1, c.w);
          const int h = std::clamp(static_cast<int>(bitmap.getHeight()), 1, c.coverH);
          art = Rect{c.x + (c.w - w) / 2, c.y + c.coverH - h, w, h};
          drawn = BaseTheme::drawCoverThumbFill(renderer, bitmap, art);
          if (!drawn) art = Rect{c.x, c.y, c.w, c.coverH};
        }
        file.close();
      }
    }
    if (!drawn) {
      // No cover: a gray card with the title in it.
      renderer.fillRectDither(c.x, c.y, c.w, c.coverH, Color::LightGray);
      int ty = c.y + c.coverH / 2 - lh;
      for (const auto& line :
           renderer.wrappedText(SMALL_FONT_ID, book.title.c_str(), c.w - 12, 3, EpdFontFamily::BOLD)) {
        const int w = renderer.getTextWidth(SMALL_FONT_ID, line.c_str(), EpdFontFamily::BOLD);
        renderer.drawText(SMALL_FONT_ID, c.x + (c.w - w) / 2, ty, line.c_str(), true, EpdFontFamily::BOLD);
        ty += lh;
      }
    }
    renderer.maskRoundedRectOutsideCorners(art.x, art.y, art.width, art.height, kCoverRadius);
    if (!mappedInput.hasTouch() && i == selected) {
      renderer.drawRoundedRect(art.x - 4, art.y - 4, art.width + 8, art.height + 8, 3, kCoverRadius + 4, true);
    }

    const std::string title = renderer.truncatedText(SMALL_FONT_ID, book.title.c_str(), c.w, EpdFontFamily::BOLD);
    renderer.drawText(SMALL_FONT_ID, c.x, c.y + c.coverH + 6, title.c_str(), true, EpdFontFamily::BOLD);
    if (progress[i] >= 0) {
      char percent[8];
      snprintf(percent, sizeof(percent), "%d%%", progress[i]);
      renderer.drawText(SMALL_FONT_ID, c.x, c.y + c.coverH + 6 + lh, percent);
    }
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);

  // Generate missing thumbnails once, then redraw with them.
  if (!thumbsChecked) {
    thumbsChecked = true;
    bool generated = false;
    for (auto& book : books) {
      if (book.coverBmpPath.empty() || Storage.exists(UITheme::getCoverThumbPath(book.coverBmpPath, thumbH).c_str())) {
        continue;
      }
      if (!generated) GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
      ensureCoverThumb(book, thumbH);
      generated = true;
    }
    if (generated) requestUpdate();
  }
}
