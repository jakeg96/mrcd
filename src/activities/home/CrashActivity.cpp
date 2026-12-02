#include "CrashActivity.h"

#include <GfxRenderer.h>
#include <HalSystem.h>
#include <I18n.h>

#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "components/icons/statusIcons56.h"

void CrashActivity::onEnter() {
  Activity::onEnter();

  panicMessage = HalSystem::getPanicInfo(false);
  if (panicMessage.empty()) {
    panicMessage = tr(STR_CRASH_NO_REASON);
  }

  requestUpdateAndWait();
}

void CrashActivity::loop() {
  int x = 0;
  int y = 0;
  if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasScreenTapped(x, y)) {
    finish();
  }
}

void CrashActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  // A dead end, not a pushed screen: status strip only, no title or back.
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, "", nullptr, false);

  const char* details[] = {tr(STR_CRASH_REASON), panicMessage.c_str(), tr(STR_CRASH_REPORT_SAVED), "crash_report.txt"};
  screen_blocks::Message message;
  message.icon = &icon_status_alert_56;
  message.title = tr(STR_CRASH_TITLE);
  message.body = tr(STR_CRASH_DESCRIPTION);
  message.details = details;
  message.detailPairs = 2;
  message.large = true;
  const int top = metrics.topPadding + metrics.headerHeight;
  // Any tap or Back dismisses, so the button is drawn only.
  screen_blocks::drawMessage(renderer,
                             freeink::ui::Rect{0, static_cast<int16_t>(top), static_cast<int16_t>(pageWidth),
                                               static_cast<int16_t>(renderer.getScreenHeight() - top)},
                             message, tr(STR_CONTINUE));
  renderer.displayBuffer();
}
