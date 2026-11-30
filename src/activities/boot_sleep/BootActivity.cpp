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
  const int logoY = mrcdLogoTop(pageHeight);
  drawSdkIcon(renderer, mrcd_logo, (pageWidth - mrcd_logo.w) / 2, logoY);
  renderer.drawCenteredText(SMALL_FONT_ID, logoY + mrcd_logo.h + 20, tr(STR_BOOTING));
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight - 30, CROSSPOINT_VERSION);
  renderer.displayBuffer();
}
