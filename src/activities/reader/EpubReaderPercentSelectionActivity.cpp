#include "EpubReaderPercentSelectionActivity.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "components/ScreenBlocks.h"
#include "components/UIScale.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_SLIDER = 1;
constexpr fui::ActionId ACTION_STEP = 2;
constexpr fui::ActionId ACTION_OK = 4;
// Fine/coarse step sizes for percent adjustments (buttons and -/+ tap zones).
constexpr int kSmallStep = 1;
constexpr int kLargeStep = 10;
}  // namespace

EpubReaderPercentSelectionActivity::EpubReaderPercentSelectionActivity(GfxRenderer& renderer,
                                                                       MappedInputManager& mappedInput,
                                                                       const int initialPercent,
                                                                       const ChapterLookup chapterLookup,
                                                                       const void* chapterContext)
    : Activity("EpubReaderPercentSelection", renderer, mappedInput),
      UiAppHost(renderer),
      percent(initialPercent),
      chapterLookup(chapterLookup),
      chapterContext(chapterContext) {}

void EpubReaderPercentSelectionActivity::onEnter() {
  Activity::onEnter();
  resetUi();
  app.on(ACTION_SLIDER, &EpubReaderPercentSelectionActivity::onSliderEvent, this);
  app.on(ACTION_STEP, &EpubReaderPercentSelectionActivity::onStepEvent, this);
  app.on(ACTION_OK, &EpubReaderPercentSelectionActivity::onOkEvent, this);
  app.setScreen(&EpubReaderPercentSelectionActivity::percentScreen, this);
  // Set up rendering task and mark first frame dirty.
  requestUpdate();
}

void EpubReaderPercentSelectionActivity::onExit() { Activity::onExit(); }

void EpubReaderPercentSelectionActivity::adjustPercent(const int delta) {
  // Wrap using a 100-value ring (0% and 100% are the same wrap point), but keep 100 as the
  // natural landing value when reached without crossing the boundary (e.g. 90 + 10 = 100).
  const int raw = percent + delta;
  if (raw > 0 && raw % 100 == 0) {
    percent = 100;
  } else {
    percent = ((raw % 100) + 100) % 100;
  }
  requestUpdate();
}

void EpubReaderPercentSelectionActivity::setPercent(const int value) {
  const int clamped = std::clamp(value, 0, 100);
  if (clamped == percent) return;
  percent = clamped;
  requestUpdate();
}

void EpubReaderPercentSelectionActivity::onSliderEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<EpubReaderPercentSelectionActivity*>(user);
  if (event.dragPermille < 0) return;
  self->setPercent((static_cast<int>(event.dragPermille) * 100 + 500) / 1000);
}

void EpubReaderPercentSelectionActivity::onStepEvent(const fui::ActionEvent& event, void* user) {
  // The on-screen buttons stop at the ends; the physical buttons wrap.
  auto* self = static_cast<EpubReaderPercentSelectionActivity*>(user);
  self->setPercent(self->percent + event.value);
}

void EpubReaderPercentSelectionActivity::onOkEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<EpubReaderPercentSelectionActivity*>(user);
  self->app.clearTapFlash();  // the tap leaves this screen
  self->confirm();
}

void EpubReaderPercentSelectionActivity::cancel() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void EpubReaderPercentSelectionActivity::confirm() {
  setResult(PercentResult{percent});
  finish();
}

void EpubReaderPercentSelectionActivity::loop() {
  // Touch goes through the FreeInkApp: render() registered the slider and -/+ hit
  // rects; the slider follows the finger via InputDrag (dragPermille per held frame).
  // Runs before the Back handler because the release of a drag can also register as a
  // swipe (e.g. the left-edge rightward back gesture) — the drag must consume it so it
  // can't cancel the dialog or step the percent.
  const auto route = routeTouch(mappedInput, false, /*routeHeld=*/true);
  if (route.routed && app.invalidated()) requestUpdate();
  if (route) {
    if (route.event.dragPermille >= 0) draggingSlider = true;
    return;
  }
  if (routingReady() && draggingSlider) {
    // Drag ended (possibly off the slider): swallow the tap/swipe events it produced.
    if (!route.snap.touchHeld) draggingSlider = false;
    return;
  }
  // Back cancels, confirm selects, arrows adjust the percent.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    cancel();
    return;
  }

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Right) {
    adjustPercent(kLargeStep);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Left) {
    adjustPercent(-kLargeStep);
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    confirm();
    return;
  }

  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left}, [this] { adjustPercent(-kSmallStep); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right}, [this] { adjustPercent(kSmallStep); });

  // On edge-button boards (X3, X4 Pro) the side buttons sit on the left/right edges of the screen rather
  // than as a vertical up/down rocker (X4), so BTN_UP is physically the left button and BTN_DOWN the right
  // one. Flip the large-step direction there so the left button decreases and the right button increases.
  const int upDelta = gpio.hasEdgeSideButtons() ? -kLargeStep : kLargeStep;
  const int downDelta = gpio.hasEdgeSideButtons() ? kLargeStep : -kLargeStep;
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Up}, [this, upDelta] { adjustPercent(upDelta); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down},
                                       [this, downDelta] { adjustPercent(downDelta); });
}

void EpubReaderPercentSelectionActivity::percentScreen(UiScreen& screen, void* user) {
  static_cast<EpubReaderPercentSelectionActivity*>(user)->buildPercentScreen(screen);
}

void EpubReaderPercentSelectionActivity::buildPercentScreen(UiScreen& screen) {
  // Layout from the "Go to %" board: header, 58px readout, chapter line, thin
  // slider with a round knob, -10/-1/+1/+10, and a full-width Go button.
  constexpr int16_t kKnob = 28;
  constexpr int16_t kSliderH = 44;
  constexpr int16_t kStepGap = 8;
  constexpr int16_t kFootGap = 20;
  catalogScreenHeader(screen, renderer, tr(STR_GO_TO_PERCENT));
  auto& target = screen.target();
  const fui::Rect body = screen.body();
  const int16_t side = static_cast<int16_t>(UITheme::getInstance().getMetrics().contentSidePadding);
  const fui::Rect column{static_cast<int16_t>(body.x + side), body.y, static_cast<int16_t>(body.width - 2 * side),
                         body.height};

  if (chapterLookup && chapterPercent != percent) {
    chapterName = chapterLookup(chapterContext, percent);
    chapterPercent = percent;
  }

  // Readout in the 58px headword face (digits and % are ASCII).
  uiTarget.setFont(fui::GfxRendererTarget::FONT_TITLE, DICT_HEADWORD_FONT_ID);
  fui::TextStyle readoutText;
  readoutText.font = fui::GfxRendererTarget::FONT_TITLE;
  readoutText.align = fui::TextAlign::Center;
  fui::TextStyle chapterText;
  chapterText.font = fui::GfxRendererTarget::FONT_LABEL;  // 16px
  chapterText.align = fui::TextAlign::Center;
  const int16_t readoutH = target.lineHeight(readoutText.font);
  const int16_t chapterH = chapterName.empty() ? 0 : static_cast<int16_t>(target.lineHeight(chapterText.font) + 8);

  // Bottom-up: Go button, then the centred block in the space above it.
  const int16_t goY = static_cast<int16_t>(column.y + column.height - kFootGap - screen_blocks::BUTTON_HEIGHT);
  const int16_t blockH = static_cast<int16_t>(readoutH + chapterH + 40 + kSliderH + 16 + screen_blocks::BUTTON_HEIGHT);
  int16_t y = static_cast<int16_t>(column.y + std::max(0, (goY - column.y - 40 - blockH) / 2));

  char readout[16];
  snprintf(readout, sizeof(readout), "%d%%", percent);
  target.text(fui::Rect{column.x, y, column.width, readoutH}, readout, readoutText);
  // Give the title slot back: it persists across builds and the header
  // draws from it on the next repaint.
  uiTarget.setFont(fui::GfxRendererTarget::FONT_TITLE, uiScaleSpec().titleFontId);
  y = static_cast<int16_t>(y + readoutH);
  if (!chapterName.empty()) {
    y = static_cast<int16_t>(y + 8);
    target.text(fui::Rect{column.x, y, column.width, static_cast<int16_t>(chapterH - 8)}, chapterName.c_str(),
                chapterText);
    y = static_cast<int16_t>(y + chapterH - 8);
  }
  y = static_cast<int16_t>(y + 40);

  // Slider: 4px track, filled to the value, and a white knob with a 3px ring.
  // The whole 44px band takes taps and drags.
  const fui::Rect band{column.x, y, column.width, kSliderH};
  screen.frame().hit(band, ACTION_SLIDER, 0, fui::InputTouch | fui::InputDrag);
  const int16_t trackY = static_cast<int16_t>(y + (kSliderH - 4) / 2);
  const int16_t travel = static_cast<int16_t>(column.width - kKnob);
  const int16_t knobX = static_cast<int16_t>(column.x + travel * percent / 100);
  target.fill(fui::Rect{column.x, trackY, column.width, 4}, fui::Paint::dither(fui::Color::LightGray), 2);
  target.fill(fui::Rect{column.x, trackY, static_cast<int16_t>(knobX + kKnob / 2 - column.x), 4},
              fui::Paint::solid(fui::Color::Black), 2);
  const fui::Rect knob{knobX, static_cast<int16_t>(y + (kSliderH - kKnob) / 2), kKnob, kKnob};
  target.fill(knob, fui::Paint::solid(fui::Color::White), kKnob / 2);
  target.stroke(knob, fui::Paint::solid(fui::Color::Black), 3, kKnob / 2);
  y = static_cast<int16_t>(y + kSliderH + 16);

  fui::TextStyle stepText;
  stepText.font = fui::GfxRendererTarget::FONT_BODY;  // 20px
  stepText.bold = true;
  stepText.align = fui::TextAlign::Center;
  static constexpr int16_t kSteps[] = {-kLargeStep, -kSmallStep, kSmallStep, kLargeStep};
  static constexpr const char* kStepLabels[] = {
      "\xE2\x88\x92"
      "10",
      "\xE2\x88\x92"
      "1",
      "+1", "+10"};
  const int16_t stepW = static_cast<int16_t>((column.width - 3 * kStepGap) / 4);
  for (int i = 0; i < 4; ++i) {
    fui::ButtonProps step;
    step.label = kStepLabels[i];
    step.action = ACTION_STEP;
    step.value = kSteps[i];
    step.styles = screen_blocks::buttonStyles(false);
    step.radius = screen_blocks::BUTTON_RADIUS;
    step.text = stepText;
    step.enabled = kSteps[i] < 0 ? percent > 0 : percent < 100;
    screen.button(step, fui::Rect{static_cast<int16_t>(column.x + i * (stepW + kStepGap)), y, stepW,
                                  screen_blocks::BUTTON_HEIGHT});
  }

  char goLabel[48];
  snprintf(goLabel, sizeof(goLabel), I18N.get(StrId::STR_GO_TO_PERCENT_VALUE), percent);
  fui::ButtonProps go;
  go.label = goLabel;
  go.action = ACTION_OK;
  go.styles = screen_blocks::buttonStyles(true);
  go.radius = screen_blocks::BUTTON_RADIUS;
  go.text = stepText;
  screen.button(go, fui::Rect{column.x, goY, column.width, screen_blocks::BUTTON_HEIGHT});
}

void EpubReaderPercentSelectionActivity::render(RenderLock&&) {
  renderer.clearScreen();
  renderUi();

  // Button hints follow the current front button layout.
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), "-", "+");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
