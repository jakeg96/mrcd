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

constexpr int kKeyFont = NOTOSANS_18_FONT_ID;
constexpr int kKeyGap = 8;
constexpr int kKeyRadius = 10;
constexpr int kStartKey = 4;  // "7"

struct PadKey {
  const char* label;
  Key key;
};

// clang-format off
// Row by row. Operators use the true symbols (÷ × − ±), which the UI font carries.
constexpr PadKey KEYS[CalculatorActivity::kRows * CalculatorActivity::kColumns] = {
    {"C", Key::Clear},          {"Del", Key::Delete}, {"%", Key::Percent},   {"\xC3\xB7", Key::Divide},
    {"7", Key::Digit7},         {"8", Key::Digit8},   {"9", Key::Digit9},    {"\xC3\x97", Key::Multiply},
    {"4", Key::Digit4},         {"5", Key::Digit5},   {"6", Key::Digit6},    {"\xE2\x88\x92", Key::Subtract},
    {"1", Key::Digit1},         {"2", Key::Digit2},   {"3", Key::Digit3},    {"+", Key::Add},
    {"\xC2\xB1", Key::Negate},  {"0", Key::Digit0},   {".", Key::Point},     {"=", Key::Equals},
};
// clang-format on
}  // namespace

void CalculatorActivity::onEnter() {
  Activity::onEnter();
  selected = kStartKey;
  showSelection = !mappedInput.hasTouch();
  requestUpdate();
}

void CalculatorActivity::pressKey(const int index) {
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
  const int row = (selected / kColumns + dRow + kRows) % kRows;
  const int column = (selected % kColumns + dColumn + kColumns) % kColumns;
  selected = row * kColumns + column;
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
    const int column = (x - padLeft) / (keyW + kKeyGap);
    const int row = (y - padTop) / (keyH + kKeyGap);
    if (column < kColumns && row < kRows) {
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

  // Display: the pending "12 +" line, then the number, both right-aligned.
  int y = metrics.topPadding + metrics.headerHeight + 16;
  const int pendingH = renderer.getLineHeight(UI_12_FONT_ID);
  const char* pending = calculator.pendingLine();
  if (pending[0]) {
    renderer.drawText(UI_12_FONT_ID, right - renderer.getTextWidth(UI_12_FONT_ID, pending), y, pending);
  }
  y += pendingH + 4;

  // The largest font the number fits in; a full twelve digits steps down.
  const char* number = calculator.display();
  int numberFont = NOTOSANS_18_FONT_ID;
  for (const int font : {NOTOSANS_18_FONT_ID, NOTOSANS_16_FONT_ID, NOTOSANS_14_FONT_ID}) {
    numberFont = font;
    if (renderer.getTextWidth(font, number, EpdFontFamily::BOLD) <= width) break;
  }
  const int numberH = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const int numberLh = renderer.getLineHeight(numberFont);
  renderer.drawText(numberFont, right - renderer.getTextWidth(numberFont, number, EpdFontFamily::BOLD),
                    y + numberH - numberLh, number, true, EpdFontFamily::BOLD);
  y += numberH + 16;
  renderer.fillRect(left, y, width, 2);
  y += 2 + 16;

  // Keypad fills the rest of the screen.
  const int bottom = content.y + content.height - side;
  padLeft = left;
  padTop = y;
  keyW = (width - (kColumns - 1) * kKeyGap) / kColumns;
  keyH = std::max(1, (bottom - padTop - (kRows - 1) * kKeyGap) / kRows);
  const int keyLh = renderer.getLineHeight(kKeyFont);
  for (int i = 0; i < kRows * kColumns; ++i) {
    const int kx = padLeft + (i % kColumns) * (keyW + kKeyGap);
    const int ky = padTop + (i / kColumns) * (keyH + kKeyGap);
    const bool isSelected = showSelection && i == selected;
    if (isSelected) {
      renderer.fillRoundedRect(kx, ky, keyW, keyH, kKeyRadius, Color::Black);
    } else {
      renderer.drawRoundedRect(kx, ky, keyW, keyH, 2, kKeyRadius, true);
    }
    const char* label = KEYS[i].label;
    const int lw = renderer.getTextWidth(kKeyFont, label);
    renderer.drawText(kKeyFont, kx + (keyW - lw) / 2, ky + (keyH - keyLh) / 2, label, !isSelected);
  }

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
