#pragma once

#include <Calculator.h>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Four-function calculator: the sum and number above a borderless keypad.
// Tap a key, or move with Up/Down/Left/Right and press Confirm; Back returns
// Home.
class CalculatorActivity final : public Activity {
 public:
  CalculatorActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Calculator", renderer, mappedInput) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

  static constexpr int kColumns = 4;
  static constexpr int kRows = 5;

 private:
  void pressKey(int index);
  void move(int dRow, int dColumn);

  Calculator calculator;
  ButtonNavigator buttonNavigator;
  int selected = 0;
  bool showSelection = false;  // touch devices show it only once a button moves it
  // Keypad geometry, recorded by render() for taps.
  int padLeft = 0;
  int padTop = 0;
  int keyW = 0;
  int keyH = 0;
};
