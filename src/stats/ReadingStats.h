#pragma once

#include <cstdint>

// Running reading totals for the Home stats page, kept in a small binary file
// on the SD card and updated once per finished reading session.
namespace reading_stats {

struct Summary {
  uint16_t streakDays = 0;     // consecutive days with reading, ending today or yesterday
  uint32_t weekSeconds = 0;    // reading time since Monday
  uint16_t booksThisYear = 0;  // books read past 98% this calendar year
  uint32_t averageSessionSeconds = 0;
  uint32_t pagesTurned = 0;
  bool readToday = false;  // a session was recorded today (needs the clock)
  bool clockSet = false;   // today is known, so readToday means something
};

// startEpoch is UTC; the day boundaries use the device's local time zone.
void record(int64_t startEpoch, uint32_t seconds, uint32_t pages, uint16_t startProgressBp, uint16_t endProgressBp);
// Totals as of today: a streak or week that has lapsed reads as zero.
Summary load();

}  // namespace reading_stats
