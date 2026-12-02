#pragma once
#include <GfxRenderer.h>

#include <algorithm>

#include "components/ScreenBlocks.h"
#include "components/UIScale.h"
#include "components/UiAppHost.h"
#include "fontIds.h"

// Full-screen number stepper (design "SetStepper"): header with back, a small
// uppercase caption, round [−] readout [+] row, and a short help line. The
// value applies when the screen is left; there is no confirm button.
struct UiStepperSpec {
  const char* title = nullptr;           // header title
  const char* caption = nullptr;         // optional, drawn uppercase above the row
  const char* readout = nullptr;         // preformatted current value
  const char* help = nullptr;            // optional wrapped line under the row
  freeink::ui::ActionId stepAction = 0;  // dispatched with value -1 / +1
  bool canDecrease = true;
  bool canIncrease = true;
};

namespace ui_stepper {
constexpr int16_t BUTTON_SIZE = 72;
constexpr int16_t ROW_GAP = 28;
constexpr int16_t READOUT_MIN_WIDTH = 120;
constexpr int16_t CAPTION_GAP = 24;
constexpr int16_t HELP_GAP = 28;
constexpr int16_t HELP_WIDTH = 320;
constexpr int16_t BOTTOM_LIFT = 80;  // the block sits above centre, as in the design

inline bool isAscii(const char* text) {
  for (const char* p = text; *p; ++p) {
    if (static_cast<unsigned char>(*p) >= 0x80) return false;
  }
  return true;
}
}  // namespace ui_stepper

inline void buildStepperScreen(UiAppHost::UiScreen& screen, freeink::ui::GfxRendererTarget& uiTarget,
                               const GfxRenderer& renderer, const UiStepperSpec& spec) {
  namespace fui = freeink::ui;
  using namespace ui_stepper;
  catalogScreenHeader(screen, renderer, spec.title);

  // The readout uses the 58px headword face (ASCII only); other scripts fall
  // back to the 32px face. The step glyphs use the 32px face.
  const char* readout = spec.readout ? spec.readout : "";
  uiTarget.setFont(fui::GfxRendererTarget::FONT_TITLE, isAscii(readout) ? DICT_HEADWORD_FONT_ID : INTER_32_FONT_ID);
  fui::TextStyle readoutText;
  readoutText.font = fui::GfxRendererTarget::FONT_TITLE;
  readoutText.align = fui::TextAlign::Center;

  fui::TextStyle caption;
  caption.font = fui::GfxRendererTarget::FONT_LABEL;  // 16px
  caption.bold = true;
  caption.align = fui::TextAlign::Center;

  fui::TextStyle help;
  help.font = fui::GfxRendererTarget::FONT_LABEL;
  help.align = fui::TextAlign::Center;
  help.maxLines = 4;

  auto& target = screen.target();
  const fui::Rect body = screen.body();
  const int16_t helpWidth = std::min<int16_t>(HELP_WIDTH, body.width);
  const int16_t captionH = spec.caption ? target.lineHeight(caption.font) : 0;
  const int16_t helpH = spec.help ? fui::measureWrappedText(target, spec.help, help, helpWidth).height : 0;
  const int16_t blockH = static_cast<int16_t>((spec.caption ? captionH + CAPTION_GAP : 0) + BUTTON_SIZE +
                                              (spec.help ? HELP_GAP + helpH : 0));
  int16_t y = static_cast<int16_t>(body.y + std::max(0, (body.height - BOTTOM_LIFT - blockH) / 2));

  if (spec.caption) {
    // Uppercase ASCII only; other scripts pass through unchanged.
    char upper[64];
    size_t i = 0;
    for (; spec.caption[i] && i + 1 < sizeof(upper); ++i) {
      const char c = spec.caption[i];
      upper[i] = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    }
    upper[i] = '\0';
    target.text(fui::Rect{body.x, y, body.width, captionH}, upper, caption);
    y = static_cast<int16_t>(y + captionH + CAPTION_GAP);
  }

  const int16_t readoutW = static_cast<int16_t>(
      std::max<int>(READOUT_MIN_WIDTH, target.measureText(readoutText.font, readout, readoutText).width));
  const int16_t rowW = static_cast<int16_t>(BUTTON_SIZE * 2 + ROW_GAP * 2 + readoutW);
  const int16_t rowX = static_cast<int16_t>(body.x + (body.width - rowW) / 2);
  const int16_t readoutH = target.lineHeight(readoutText.font);
  target.text(fui::Rect{static_cast<int16_t>(rowX + BUTTON_SIZE + ROW_GAP),
                        static_cast<int16_t>(y + (BUTTON_SIZE - readoutH) / 2), readoutW, readoutH},
              readout, readoutText);

  uiTarget.setFont(fui::GfxRendererTarget::FONT_TITLE, INTER_32_FONT_ID);
  const auto stepButton = [&](const int16_t x, const char* label, const int16_t value, const bool enabled) {
    fui::ButtonProps props;
    props.label = label;
    props.action = spec.stepAction;
    props.value = value;
    props.enabled = enabled;
    props.styles = screen_blocks::buttonStyles(false);
    props.styles.normal.radius = BUTTON_SIZE / 2;
    props.styles.selected.radius = BUTTON_SIZE / 2;
    props.styles.focused.radius = BUTTON_SIZE / 2;
    props.styles.active.radius = BUTTON_SIZE / 2;
    props.styles.disabled.radius = BUTTON_SIZE / 2;
    props.radius = BUTTON_SIZE / 2;
    props.text.font = fui::GfxRendererTarget::FONT_TITLE;
    props.text.align = fui::TextAlign::Center;
    // Split the row gap so the two tap bands never overlap the readout's
    // neighbour; each button keeps its own 72px visual circle.
    props.hitPadding = fui::Insets{8, ROW_GAP / 2, 8, ROW_GAP / 2};
    screen.button(props, fui::Rect{x, y, BUTTON_SIZE, BUTTON_SIZE});
  };
  stepButton(rowX, "\xE2\x88\x92", -1, spec.canDecrease);
  stepButton(static_cast<int16_t>(rowX + rowW - BUTTON_SIZE), "+", +1, spec.canIncrease);
  y = static_cast<int16_t>(y + BUTTON_SIZE);

  if (spec.help) {
    y = static_cast<int16_t>(y + HELP_GAP);
    target.text(fui::Rect{static_cast<int16_t>(body.x + (body.width - helpWidth) / 2), y, helpWidth, helpH}, spec.help,
                help);
  }
  // Give the title slot back: it persists across builds and the header
  // draws from it on the next repaint.
  uiTarget.setFont(fui::GfxRendererTarget::FONT_TITLE, uiScaleSpec().titleFontId);
}
