#include "FullScreenMessageActivity.h"

#include <GfxRenderer.h>

#include "components/ScreenBlocks.h"

void FullScreenMessageActivity::onEnter() {
  Activity::onEnter();

  screen_blocks::Message message;
  message.title = text.c_str();
  renderer.clearScreen();
  screen_blocks::drawMessage(renderer,
                             freeink::ui::Rect{0, 0, static_cast<int16_t>(renderer.getScreenWidth()),
                                               static_cast<int16_t>(renderer.getScreenHeight())},
                             message);
  renderer.displayBuffer(refreshMode);
}
