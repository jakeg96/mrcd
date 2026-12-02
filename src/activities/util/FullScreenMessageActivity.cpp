#include "FullScreenMessageActivity.h"

#include <GfxRenderer.h>

#include "components/ScreenBlocks.h"
#include "components/icons/statusIcons56.h"

void FullScreenMessageActivity::onEnter() {
  Activity::onEnter();

  screen_blocks::Message message;
  // The one caller reports a fault (SD card error): the alert mark.
  message.icon = &icon_status_alert_56;
  message.title = text.c_str();
  message.large = true;
  renderer.clearScreen();
  screen_blocks::drawMessage(renderer,
                             freeink::ui::Rect{0, 0, static_cast<int16_t>(renderer.getScreenWidth()),
                                               static_cast<int16_t>(renderer.getScreenHeight())},
                             message);
  renderer.displayBuffer(refreshMode);
}
