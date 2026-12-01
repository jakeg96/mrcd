#include "CalendarActivity.h"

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
#include "fontIds.h"

extern HalClock halClock;

namespace {
constexpr int kDayFont = NOTOSANS_16_FONT_ID;
constexpr int kMonthFont = NOTOSANS_18_FONT_ID;
constexpr int kCellRadius = 10;
constexpr int kChevronSize = 32;              // tap target around each month arrow
constexpr const char* kPrevArrow = "â¹";  // ‹
constexpr const char* kNextArrow = "âº";  // ›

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

  // Month row (‹ Month Year ›), weekday initials, then six weeks, centred
  // together in the space below the header.
  const int side = metrics.contentSidePadding;
  const int cellW = (content.width - 2 * side) / 7;
  const int cellH = renderer.getLineHeight(kDayFont) + 18;
  const int monthH = renderer.getLineHeight(kMonthFont) + 24;
  const int labelH = renderer.getLineHeight(SMALL_FONT_ID) + 14;
  const int firstColumn = weekdayMondayFirst(year, month, 1);
  const int days = daysInMonth(year, month);
  const int top = metrics.topPadding + metrics.headerHeight;
  const int blockH = monthH + labelH + 6 * cellH;  // fixed six-week height keeps the grid still between months
  const int monthY = top + std::max(16, (renderer.getScreenHeight() - top - blockH) / 2);
  const int left = content.x + side;

  renderer.drawCenteredText(kMonthFont, monthY, title, true, EpdFontFamily::BOLD);
  // Arrows sit in the outer columns, level with the month name.
  chevronY = monthY + (renderer.getLineHeight(kMonthFont) - kChevronSize) / 2;
  leftChevronX = left + (cellW - kChevronSize) / 2;
  rightChevronX = left + 6 * cellW + (cellW - kChevronSize) / 2;
  const int arrowW = renderer.getTextWidth(kMonthFont, kPrevArrow);
  renderer.drawText(kMonthFont, left + (cellW - arrowW) / 2, monthY, kPrevArrow);
  renderer.drawText(kMonthFont, left + 6 * cellW + (cellW - arrowW) / 2, monthY, kNextArrow);

  const int gridTop = monthY + monthH;
  static constexpr StrId WEEKDAYS[] = {StrId::STR_CAL_MON, StrId::STR_CAL_TUE, StrId::STR_CAL_WED, StrId::STR_CAL_THU,
                                       StrId::STR_CAL_FRI, StrId::STR_CAL_SAT, StrId::STR_CAL_SUN};
  for (int c = 0; c < 7; ++c) {
    const char* label = I18N.get(WEEKDAYS[c]);
    const int w = renderer.getTextWidth(SMALL_FONT_ID, label, EpdFontFamily::BOLD);
    renderer.drawText(SMALL_FONT_ID, left + c * cellW + (cellW - w) / 2, gridTop, label, true, EpdFontFamily::BOLD);
  }

  const int dayLh = renderer.getLineHeight(kDayFont);
  for (int day = 1; day <= days; ++day) {
    const int cell = firstColumn + day - 1;
    const int x = left + (cell % 7) * cellW;
    const int y = gridTop + labelH + (cell / 7) * cellH;
    char text[4];
    snprintf(text, sizeof(text), "%d", day);
    const bool today = year == todayYear && month == todayMonth && day == todayDay;
    if (today) {
      const int size = std::min(cellW, cellH) - 4;
      renderer.fillRoundedRect(x + (cellW - size) / 2, y + (cellH - size) / 2, size, size, kCellRadius, Color::Black);
    }
    const int w = renderer.getTextWidth(kDayFont, text, EpdFontFamily::BOLD);
    renderer.drawText(kDayFont, x + (cellW - w) / 2, y + (cellH - dayLh) / 2, text, !today, EpdFontFamily::BOLD);
  }

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
