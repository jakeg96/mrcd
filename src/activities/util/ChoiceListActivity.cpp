#include "ChoiceListActivity.h"

#include <GfxRenderer.h>

#include <utility>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/icons/check24.h"

namespace fui = freeink::ui;

ChoiceListActivity::ChoiceListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string title,
                                       std::vector<std::string> options, const int currentIndex)
    : UiListActivity("ChoiceList", renderer, mappedInput),
      title(std::move(title)),
      options(std::move(options)),
      currentIndex(currentIndex) {}

void ChoiceListActivity::onEnter() {
  UiListActivity::onEnter();
  check = fui::bitmapFromIcon(icon_check_24);
  rows.assign(options.size(), fui::ListItem{});
  for (size_t i = 0; i < options.size(); ++i) {
    rows[i].label = options[i].c_str();
    rows[i].actionValue = static_cast<int16_t>(i);
    if (static_cast<int>(i) == currentIndex) {
      rows[i].bold = true;
      rows[i].valueIcon = &check;
    }
  }
  // Open on the current option; the first build pulls the viewport to it.
  nav.selected = currentIndex >= 0 && currentIndex < listCount() ? currentIndex : 0;
}

void ChoiceListActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();  // the tap leaves this screen
  setResult(ChoiceResult{index});
  finish();
}

void ChoiceListActivity::onBackButton() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void ChoiceListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  // Content: the safe area minus the header band GUI.drawHeader paints.
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rows.data();
  props.count = static_cast<uint16_t>(rows.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  settingsRowStyle(props);
  props.rowHeight = 56;
  syncListViewport(screen, props);
  screen.list(props);
}
