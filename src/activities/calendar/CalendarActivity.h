#pragma once

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// View-only month calendar with today highlighted. Chevrons or sideways
// swipes change the month; Back returns Home.
class CalendarActivity final : public Activity {
 public:
  CalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Calendar", renderer, mappedInput) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void changeMonth(int delta);

  ButtonNavigator buttonNavigator;
  bool hasDate = false;
  int todayYear = 0;
  int todayMonth = 0;  // 1..12
  int todayDay = 0;
  int year = 0;  // month shown
  int month = 0;
  int chevronY = 0;  // header chevron row, recorded by render() for taps
  int leftChevronX = 0;
  int rightChevronX = 0;
};
