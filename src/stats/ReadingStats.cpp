#include "ReadingStats.h"

#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>

#include <ctime>

namespace reading_stats {
namespace {

constexpr const char* FILE_PATH = "/.crosspoint/reading_stats.bin";
constexpr uint32_t MAGIC = 0x52535431;  // "RST1"
constexpr uint16_t FINISHED_BP = 9800;  // 98% counts as finished

struct Stored {
  uint32_t magic = MAGIC;
  int32_t lastDay = -1;  // local days since 1970-01-01
  uint16_t streak = 0;
  uint16_t booksYearCount = 0;
  int32_t weekStartDay = -1;
  uint32_t weekSeconds = 0;
  int32_t booksYear = 0;
  uint32_t sessions = 0;
  uint32_t totalSeconds = 0;
  uint32_t pages = 0;
};

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
int32_t daysFromCivil(int y, const unsigned m, const unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int32_t>(doe) - 719468;
}

int32_t localDay(const struct tm& t) { return daysFromCivil(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday); }
int32_t weekStart(const int32_t day) { return day - ((day + 3) % 7); }  // 1970-01-01 was a Thursday

bool readStored(Stored& out) {
  HalFile file;
  if (!Storage.openFileForRead("STATS", FILE_PATH, file)) return false;
  const bool ok = file.read(&out, sizeof(out)) == static_cast<int>(sizeof(out)) && out.magic == MAGIC;
  file.close();
  return ok;
}

}  // namespace

void record(const int64_t startEpoch, const uint32_t seconds, const uint32_t pages, const uint16_t startProgressBp,
            const uint16_t endProgressBp) {
  if (startEpoch <= 0 || seconds == 0) return;
  Stored s;
  if (!readStored(s)) s = Stored{};

  const time_t at = static_cast<time_t>(startEpoch);
  struct tm local{};
  localtime_r(&at, &local);
  const int32_t day = localDay(local);

  if (day == s.lastDay + 1) {
    ++s.streak;
  } else if (day != s.lastDay) {
    s.streak = 1;
  }
  if (day > s.lastDay) s.lastDay = day;

  if (weekStart(day) != s.weekStartDay) {
    s.weekStartDay = weekStart(day);
    s.weekSeconds = 0;
  }
  s.weekSeconds += seconds;

  const int year = local.tm_year + 1900;
  if (year != s.booksYear) {
    s.booksYear = year;
    s.booksYearCount = 0;
  }
  if (endProgressBp >= FINISHED_BP && startProgressBp < FINISHED_BP) ++s.booksYearCount;

  ++s.sessions;
  s.totalSeconds += seconds;
  s.pages += pages;

  Storage.mkdir("/.crosspoint");
  HalFile file = Storage.open(FILE_PATH, O_WRITE | O_CREAT | O_TRUNC);
  if (!file || file.write(&s, sizeof(s)) != sizeof(s)) LOG_ERR("STATS", "Cannot save reading stats");
  if (file) file.close();
}

Summary load() {
  Summary out;
  Stored s;
  if (!readStored(s)) return out;
  out.streakDays = s.streak;
  out.weekSeconds = s.weekSeconds;
  out.booksThisYear = s.booksYearCount;
  out.averageSessionSeconds = s.sessions > 0 ? s.totalSeconds / s.sessions : 0;
  out.pagesTurned = s.pages;

  struct tm now{};
  if (halClock.localTime(now)) {
    const int32_t today = localDay(now);
    out.clockSet = true;
    out.readToday = today == s.lastDay;
    if (today > s.lastDay + 1) out.streakDays = 0;
    if (weekStart(today) != s.weekStartDay) out.weekSeconds = 0;
    if (now.tm_year + 1900 != s.booksYear) out.booksThisYear = 0;
  }
  return out;
}

}  // namespace reading_stats
