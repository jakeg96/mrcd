#include "CalendarActivity.h"

#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/icons/chevronRight32.h"
#include "components/icons/headerIcons.h"
#include "fontIds.h"

extern HalClock halClock;

namespace {
// Design "Calendar": 24px Medium month and days, 16px SemiBold weekday
// initials, 52px cells with a 4px row gap, today as a filled 12px-radius cell.
constexpr int kDayFont = UI_12_FONT_ID;
constexpr int kMonthFont = UI_12_FONT_ID;
constexpr int kCellRadius = 12;
constexpr int kCellHeight = 52;
constexpr int kRowGap = 4;
constexpr int kBlockGap = 16;
constexpr int kTopGap = 16;       // header foot to the month row
constexpr int kMonthRow = 44;     // also the chevron tap boxes
constexpr int kChevronBleed = 8;  // the boxes overhang the grid edges

bool isLeapYear(const int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int daysInMonth(const int y, const int m) {
  static constexpr int DAYS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return m == 2 && isLeapYear(y) ? 29 : DAYS[m - 1];
}

// 0 = Monday ... 6 = Sunday (Sakamoto's method).
int weekdayMondayFirst(int y, const int m, const int d) {
  static constexpr int T[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y -= 1;
  const int sundayFirst = (y + y / 4 - y / 100 + y / 400 + T[m - 1] + d) % 7;
  return (sundayFirst + 6) % 7;
}
}  // namespace

void CalendarActivity::onEnter() {
  Activity::onEnter();
  struct tm now{};
  hasDate = halClock.localTime(now);
  if (hasDate) {
    todayYear = now.tm_year + 1900;
    todayMonth = now.tm_mon + 1;
    todayDay = now.tm_mday;
    year = todayYear;
    month = todayMonth;
  }
  requestUpdate();
}

void CalendarActivity::changeMonth(const int delta) {
  if (!hasDate) return;
  month += delta;
  while (month < 1) {
    month += 12;
    --year;
  }
  while (month > 12) {
    month -= 12;
    ++year;
  }
  requestUpdate();
}

void CalendarActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome(HomeMenuItem::CALENDAR);
    return;
  }
  buttonNavigator.onNext([this] { changeMonth(1); });
  buttonNavigator.onPrevious([this] { changeMonth(-1); });

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Left) {
    changeMonth(1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Right) {
    changeMonth(-1);
    return;
  }

  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y) && y >= chevronY - 12 && y < chevronY + 44) {
    if (x >= leftChevronX - 12 && x < leftChevronX + 44) {
      haptic_feedback::touchAction();
      changeMonth(-1);
    } else if (x >= rightChevronX - 12 && x < rightChevronX + 44) {
      haptic_feedback::touchAction();
      changeMonth(1);
    }
  }
}

void CalendarActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  renderer.clearScreen();

  // An app opened from Home: plain title, no back chevron.
  const Rect header{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight};
  GUI.drawHeader(renderer, header, tr(STR_CALENDAR), nullptr, false);

  if (!hasDate) {
    screen_blocks::Message empty;
    empty.title = tr(STR_CALENDAR_NO_DATE);
    empty.body = tr(STR_CALENDAR_NO_DATE_DESC);
    screen_blocks::drawMessage(
        renderer,
        freeink::ui::Rect{0, static_cast<int16_t>(header.y + header.height),
                          static_cast<int16_t>(renderer.getScreenWidth()),
                          static_cast<int16_t>(renderer.getScreenHeight() - header.y - header.height)},
        empty);
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  char title[32] = "";
  struct tm first{};
  first.tm_year = year - 1900;
  first.tm_mon = month - 1;
  first.tm_mday = 1;
  strftime(title, sizeof(title), "%B %Y", &first);

  // Month row with chevrons, weekday initials, then the weeks, top-aligned
  // under the header so the grid stays still between months.
  const int side = metrics.contentSidePadding;
  const int gridW = content.width - 2 * side;
  const int left = content.x + side;
  const int firstColumn = weekdayMondayFirst(year, month, 1);
  const int days = daysInMonth(year, month);
  const int monthY = metrics.topPadding + metrics.headerHeight + kTopGap;

  const int monthLh = renderer.getLineHeight(kMonthFont);
  renderer.drawCenteredText(kMonthFont, monthY + (kMonthRow - monthLh) / 2, title, true, EpdFontFamily::REGULAR);
  chevronY = monthY;
  leftChevronX = left - kChevronBleed;
  rightChevronX = left + gridW + kChevronBleed - kMonthRow;
  {
    namespace fui = freeink::ui;
    fui::GfxRendererTarget target = makeUiTarget(renderer);
    const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
    target.bitmap(fui::Rect{static_cast<int16_t>(leftChevronX), static_cast<int16_t>(chevronY), kMonthRow, kMonthRow},
                  fui::bitmapFromIcon(icon_header_back_32), fui::BitmapMode::Center, ink);
    target.bitmap(fui::Rect{static_cast<int16_t>(rightChevronX), static_cast<int16_t>(chevronY), kMonthRow, kMonthRow},
                  fui::bitmapFromIcon(icon_chevron_right_32), fui::BitmapMode::Center, ink);
  }

  const int labelY = monthY + kMonthRow + kBlockGap;
  static constexpr StrId WEEKDAYS[] = {StrId::STR_CAL_MON, StrId::STR_CAL_TUE, StrId::STR_CAL_WED, StrId::STR_CAL_THU,
                                       StrId::STR_CAL_FRI, StrId::STR_CAL_SAT, StrId::STR_CAL_SUN};
  const auto cellX = [&](const int column) { return left + column * gridW / 7; };
  const auto cellWidth = [&](const int column) { return cellX(column + 1) - cellX(column); };
  for (int c = 0; c < 7; ++c) {
    const char* label = I18N.get(WEEKDAYS[c]);
    const int w = renderer.getTextWidth(SMALL_FONT_ID, label, EpdFontFamily::BOLD);
    renderer.drawText(SMALL_FONT_ID, cellX(c) + (cellWidth(c) - w) / 2, labelY, label, true, EpdFontFamily::BOLD);
  }

  const int gridTop = labelY + renderer.getLineHeight(SMALL_FONT_ID) + kBlockGap;
  const int dayLh = renderer.getLineHeight(kDayFont);
  for (int day = 1; day <= days; ++day) {
    const int cell = firstColumn + day - 1;
    const int column = cell % 7;
    const int x = cellX(column);
    const int w = cellWidth(column);
    const int y = gridTop + (cell / 7) * (kCellHeight + kRowGap);
    char text[4];
    snprintf(text, sizeof(text), "%d", day);
    const bool today = year == todayYear && month == todayMonth && day == todayDay;
    if (today) renderer.fillRoundedRect(x, y, w, kCellHeight, kCellRadius, Color::Black);
    const int textW = renderer.getTextWidth(kDayFont, text, EpdFontFamily::REGULAR);
    renderer.drawText(kDayFont, x + (w - textW) / 2, y + (kCellHeight - dayLh) / 2, text, !today,
                      EpdFontFamily::REGULAR);
  }

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
