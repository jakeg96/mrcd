#include "BootActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "components/SdkIcon.h"
#include "fontIds.h"
#include "images/MrcdLogo.h"

void BootActivity::onEnter() {
  Activity::onEnter();

  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  renderer.clearScreen();
  drawSdkIcon(renderer, mrcd_logo, (pageWidth - mrcd_logo.w) / 2, (pageHeight - mrcd_logo.h) / 2);
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight / 2 + mrcd_logo.h / 2 + 20, tr(STR_BOOTING));
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight - 30, CROSSPOINT_VERSION);
  renderer.displayBuffer();
}
