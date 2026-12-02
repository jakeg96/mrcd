#include "AboutActivity.h"

#include <BoardConfig.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "DeviceDetailsActivity.h"
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "images/MrcdLogo.h"

AboutActivity::AboutActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("About", renderer, mappedInput) {}

const char* AboutActivity::headerTitle() const { return tr(STR_ABOUT); }

void AboutActivity::activateIndex(int) {
  app.clearTapFlash();
  if (auto activity = makeUniqueNoThrow<DeviceDetailsActivity>(renderer, mappedInput)) {
    startActivityForResult(std::move(activity), nullptr);
  } else {
    LOG_ERR("ABOUT", "OOM: DeviceDetailsActivity");
  }
}

void AboutActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(freeink::ui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight),
                                                        0, static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  // Product facts, not device diagnostics: the hardware list is one tap away.
  const char* details[] = {tr(STR_ABOUT_VERSION),  CROSSPOINT_VERSION,  tr(STR_ABOUT_DEVICE),  BoardConfig::ACTIVE.name,
                           tr(STR_ABOUT_BUILT_ON), "CrossPoint Reader", tr(STR_ABOUT_LICENCE), "MIT"};
  screen_blocks::Message message;
  message.icon = &mrcd_logo;
  message.body = tr(STR_ABOUT_TAGLINE);
  message.details = details;
  message.detailPairs = 4;
  message.note = "jakegreen.dev";
  message.largeNote = true;
  screen_blocks::MessageButton detailsButton;
  detailsButton.label = tr(STR_DEVICE_DETAILS);
  detailsButton.action = ACTION_ROW;
  detailsButton.outline = true;
  screen_blocks::messageScreen(screen, message, detailsButton, {}, true);
}
