#include "CalculatorActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>

#include <algorithm>

#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
using Key = Calculator::Key;

constexpr int kKeyFont = INTER_32_FONT_ID;
constexpr int kSumFont = INTER_32_FONT_ID;  // design: 32px Medium sum over the number
constexpr int kSumGap = 6;
constexpr int kKeyRadius = 10;
constexpr int kStartKey = 4;  // "7"

struct PadKey {
  const char* label;  // nullptr: empty cell
  Key key;
};

// clang-format off
// Row by row. Operators use the true symbols (± ÷ × −), which the UI font carries.
constexpr PadKey KEYS[CalculatorActivity::kRows * CalculatorActivity::kColumns] = {
    {"C", Key::Clear},   {"\xC2\xB1", Key::Negate}, {"%", Key::Percent}, {"\xC3\xB7", Key::Divide},
    {"7", Key::Digit7},  {"8", Key::Digit8},        {"9", Key::Digit9},  {"\xC3\x97", Key::Multiply},
    {"4", Key::Digit4},  {"5", Key::Digit5},        {"6", Key::Digit6},  {"\xE2\x88\x92", Key::Subtract},
    {"1", Key::Digit1},  {"2", Key::Digit2},        {"3", Key::Digit3},  {"+", Key::Add},
    {nullptr, Key::Clear}, {"0", Key::Digit0},      {".", Key::Point},   {"=", Key::Equals},
};
// clang-format on

// The number: the design's large digits, stepping down until it fits.
constexpr int NUMBER_FONTS[] = {CALC_DIGITS_44_FONT_ID, CALC_DIGITS_30_FONT_ID, INTER_32_FONT_ID};
}  // namespace

void CalculatorActivity::onEnter() {
  Activity::onEnter();
  selected = kStartKey;
  showSelection = !mappedInput.hasTouch();
  requestUpdate();
}

void CalculatorActivity::pressKey(const int index) {
  if (!KEYS[index].label) return;
  calculator.press(KEYS[index].key);
  requestUpdate();
}

void CalculatorActivity::move(const int dRow, const int dColumn) {
  if (!showSelection) {
    // The first button press on a touch device only reveals the selection.
    showSelection = true;
    requestUpdate();
    return;
  }
  do {
    const int row = (selected / kColumns + dRow + kRows) % kRows;
    const int column = (selected % kColumns + dColumn + kColumns) % kColumns;
    selected = row * kColumns + column;
  } while (!KEYS[selected].label);  // step over the empty cell
  requestUpdate();
}

void CalculatorActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome(HomeMenuItem::CALCULATOR);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (showSelection) {
      pressKey(selected);
    } else {
      move(0, 0);
    }
    return;
  }
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Up}, [this] { move(-1, 0); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down}, [this] { move(1, 0); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left}, [this] { move(0, -1); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right}, [this] { move(0, 1); });

  int x = 0;
  int y = 0;
  if (keyW > 0 && mappedInput.wasScreenTapped(x, y) && x >= padLeft && y >= padTop) {
    const int column = (x - padLeft) / keyW;
    const int row = (y - padTop) / keyH;
    if (column < kColumns && row < kRows && KEYS[row * kColumns + column].label) {
      haptic_feedback::touchAction();
      pressKey(row * kColumns + column);
    }
  }
}

void CalculatorActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  renderer.clearScreen();

  const Rect header{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight};
  GUI.drawHeader(renderer, header, tr(STR_CALCULATOR), nullptr, false);

  const int side = metrics.contentSidePadding;
  const int left = content.x + side;
  const int width = content.width - 2 * side;
  const int right = left + width;
  const int top = metrics.topPadding + metrics.headerHeight;
  const int bottom = content.y + content.height - side;

  // Keypad: borderless keys filling the lower part of the screen.
  padLeft = left;
  keyW = width / kColumns;
  keyH = std::max(1, (bottom - top) * 57 / 100 / kRows);
  padTop = bottom - kRows * keyH;
  const int keyLh = renderer.getLineHeight(kKeyFont);
  for (int i = 0; i < kRows * kColumns; ++i) {
    const char* label = KEYS[i].label;
    if (!label) continue;
    if (KEYS[i].key == Key::Clear && calculator.clearsEntry()) label = "CE";
    const int kx = padLeft + (i % kColumns) * keyW;
    const int ky = padTop + (i / kColumns) * keyH;
    const bool isSelected = showSelection && i == selected;
    if (isSelected) renderer.fillRoundedRect(kx + 6, ky + 6, keyW - 12, keyH - 12, kKeyRadius, Color::Black);
    const int lw = renderer.getTextWidth(kKeyFont, label);
    renderer.drawText(kKeyFont, kx + (keyW - lw) / 2, ky + (keyH - keyLh) / 2, label, !isSelected);
  }

  // Display, right-aligned just above the keypad: the sum so far, then the number.
  const char* number = calculator.display();
  int numberFont = NUMBER_FONTS[0];
  for (const int font : NUMBER_FONTS) {
    numberFont = font;
    if (renderer.getTextWidth(font, number) <= width) break;
  }
  const int numberBottom = padTop - 8;
  const int numberY = numberBottom - renderer.getLineHeight(numberFont);
  renderer.drawText(numberFont, right - renderer.getTextWidth(numberFont, number), numberY, number);

  const char* sum = calculator.pendingLine();
  if (sum[0]) {
    const int sumY =
        numberBottom - renderer.getLineHeight(NUMBER_FONTS[0]) - kSumGap - renderer.getLineHeight(kSumFont);
    renderer.drawText(kSumFont, right - renderer.getTextWidth(kSumFont, sum), sumY, sum);
  }

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
