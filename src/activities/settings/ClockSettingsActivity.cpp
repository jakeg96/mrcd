#include "ClockSettingsActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <memory>

#include "ClockSyncActivity.h"
#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "TimezonePickerActivity.h"
#include "components/ScreenBlocks.h"
#include "components/UIScale.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"
#include "util/Timezones.h"

namespace fui = freeink::ui;

namespace {
// Design "SetClock": the three rows in this order; Sync clock now is the
// button at the foot (last in button navigation).
enum MenuItem {
  ITEM_FORMAT = 0,
  ITEM_TIMEZONE,
  ITEM_DST,
  ITEM_SYNC,
};
constexpr int ROW_COUNT = ITEM_SYNC;
constexpr int16_t READOUT_TOP = 32;
constexpr int16_t STATUS_GAP = 8;
constexpr int16_t LIST_GAP = 32;

const StrId menuNames[ClockSettingsActivity::ITEM_COUNT] = {
    StrId::STR_CLOCK_FORMAT,
    StrId::STR_TIMEZONE,
    StrId::STR_CLOCK_DST,
    StrId::STR_CLOCK_SYNC_NOW,
};

const StrId dstNames[CrossPointSettings::CLOCK_DST_MODE_COUNT] = {StrId::STR_CLOCK_DST_AUTO, StrId::STR_STATE_ON,
                                                                  StrId::STR_STATE_OFF};
}  // namespace

ClockSettingsActivity::ClockSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("ClockSettings", renderer, mappedInput) {}

void ClockSettingsActivity::onEnter() {
  UiListActivity::onEnter();
  for (int i = 0; i < ITEM_COUNT; i++) {
    rowItems_[i].label = I18N.get(menuNames[i]);
    rowItems_[i].actionValue = static_cast<int16_t>(i);
  }
}

const char* ClockSettingsActivity::headerTitle() const { return tr(STR_CLOCK); }

void ClockSettingsActivity::activateIndex(const int index) {
  nav.selected = index;
  app.clearTapFlash();
  switch (index) {
    case ITEM_TIMEZONE:
      if (auto activity = makeUniqueNoThrow<TimezonePickerActivity>(renderer, mappedInput)) {
        startActivityForResult(std::move(activity), nullptr);
      } else {
        LOG_ERR("CLKSET", "OOM: TimezonePickerActivity");
      }
      return;
    case ITEM_DST:
      SETTINGS.clockDst = (SETTINGS.clockDst + 1) % CrossPointSettings::CLOCK_DST_MODE_COUNT;
      timezones::applyToClock();
      break;
    case ITEM_FORMAT:
      SETTINGS.clockFormat = (SETTINGS.clockFormat + 1) % 2;
      break;
    case ITEM_SYNC:
      if (auto activity = makeUniqueNoThrow<ClockSyncActivity>(renderer, mappedInput)) {
        startActivityForResult(std::move(activity), nullptr);
      } else {
        LOG_ERR("CLKSET", "OOM: ClockSyncActivity");
      }
      return;
    default:
      return;
  }
  SETTINGS.saveToFile();
  requestUpdate();
}

void ClockSettingsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const fui::Rect syncRect = screen_blocks::footButtonRect(renderer, screen_blocks::messageArea(renderer), 0, 1);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                  static_cast<int16_t>(renderer.getScreenHeight() - syncRect.y + LIST_GAP / 2), 0});

  // The time in the 58px face, and whether it came from the internet.
  auto& target = static_cast<fui::GfxRendererTarget&>(screen.target());
  const bool synced =
      SETTINGS.clockHasBeenSynced && halClock.formatTime(syncTime_, sizeof(syncTime_), SETTINGS.clockFormat == 1);
  fui::TextStyle readout;
  readout.font = fui::GfxRendererTarget::FONT_TITLE;
  readout.align = fui::TextAlign::Center;
  fui::TextStyle status;
  status.font = fui::GfxRendererTarget::FONT_LABEL;
  status.align = fui::TextAlign::Center;
  screen.spacer(READOUT_TOP);
  target.setFont(fui::GfxRendererTarget::FONT_TITLE, DICT_HEADWORD_FONT_ID);
  target.text(screen.takeTop(target.lineHeight(readout.font), STATUS_GAP), synced ? syncTime_ : "--:--", readout);
  target.setFont(fui::GfxRendererTarget::FONT_TITLE, uiScaleSpec().titleFontId);
  target.text(screen.takeTop(target.lineHeight(status.font), LIST_GAP),
              synced ? tr(STR_CLOCK_SYNCED_STATUS) : tr(STR_CLOCK_NOT_SYNCED_STATUS), status);

  // Every value is a flash/translation string, so the render pass allocates nothing.
  rowItems_[ITEM_TIMEZONE].value = timezones::table()[timezones::activeIndex()].name;
  const uint8_t dst = SETTINGS.clockDst < CrossPointSettings::CLOCK_DST_MODE_COUNT ? SETTINGS.clockDst : uint8_t{0};
  rowItems_[ITEM_DST].value = I18N.get(dstNames[dst]);
  rowItems_[ITEM_FORMAT].value = SETTINGS.clockFormat == 1 ? tr(STR_CLOCK_FORMAT_12H) : tr(STR_CLOCK_FORMAT_24H);

  fui::ListProps props;
  props.items = rowItems_;
  props.count = ROW_COUNT;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  if (props.selectedIndex >= ROW_COUNT) props.selectedIndex = -1;  // the button holds it
  settingsRowStyle(props);
  screen.list(props);

  fui::ButtonProps sync;
  sync.label = rowItems_[ITEM_SYNC].label;
  sync.action = ACTION_ROW;
  sync.value = ITEM_SYNC;
  sync.inputMask = fui::InputTouch;
  sync.styles = screen_blocks::buttonStyles(false);
  sync.radius = screen_blocks::BUTTON_RADIUS;
  sync.text.font = fui::GfxRendererTarget::FONT_SMALL;
  sync.text.bold = true;
  sync.text.align = fui::TextAlign::Center;
  if (!mappedInput.hasTouch() && nav.selected == ITEM_SYNC) sync.state = fui::StateSelected;
  screen.button(sync, syncRect);
}
