#include "OtaUpdateActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <WiFi.h>

#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "components/icons/statusIcons56.h"
#include "fontIds.h"
#include "network/OtaUpdater.h"

void OtaUpdateActivity::onWifiSelectionComplete(const bool success) {
  if (!success) {
    LOG_ERR("OTA", "WiFi connection failed, exiting");
    finish();
    return;
  }

  LOG_DBG("OTA", "WiFi connected, checking for update");

  {
    RenderLock lock(*this);
    state = CHECKING_FOR_UPDATE;
  }
  requestUpdateAndWait();

  const auto res = updater.checkForUpdate();
  // NO_UPDATE here means the release carries no firmware asset for this board
  // (expected until per-board assets are published) — not a failure.
  if (res == OtaUpdater::NO_UPDATE) {
    LOG_DBG("OTA", "No firmware asset for this board in latest release");
    {
      RenderLock lock(*this);
      state = NO_UPDATE;
    }
    return;
  }
  if (res != OtaUpdater::OK) {
    LOG_DBG("OTA", "Update check failed: %d", res);
    {
      RenderLock lock(*this);
      state = FAILED;
    }
    return;
  }

  if (!updater.isUpdateNewer()) {
    LOG_DBG("OTA", "No new update available");
    {
      RenderLock lock(*this);
      state = NO_UPDATE;
    }
    return;
  }

  {
    RenderLock lock(*this);
    state = WAITING_CONFIRMATION;
  }
  requestUpdate();
}

void OtaUpdateActivity::onEnter() {
  Activity::onEnter();

  // Turn on WiFi immediately
  LOG_DBG("OTA", "Turning on WiFi...");
  WiFi.mode(WIFI_STA);

  // Launch WiFi selection subactivity
  LOG_DBG("OTA", "Launching WifiSelectionActivity...");
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifiSelectionComplete(!result.isCancelled); });
}

void OtaUpdateActivity::onExit() {
  Activity::onExit();

  // Success path reboots via the SHUTTING_DOWN state's plain ESP.restart()
  // (loop() above) so the new firmware boots normally. Back-out paths land
  // here with wifi still active; silent-restart to free the LWIP/mbedTLS
  // fragmentation, same as the other wifi activities.
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

int OtaUpdateActivity::tappedFootButton(const int count) {
  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return -1;
  const freeink::ui::Rect area = screen_blocks::messageArea(renderer);
  for (int i = 0; i < count; ++i) {
    if (screen_blocks::footButtonRect(renderer, area, i, count).contains(x, y)) {
      haptic_feedback::touchAction();
      return i;
    }
  }
  return -1;
}

void OtaUpdateActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();

  int percent = 0;
  if (state == UPDATE_IN_PROGRESS) {
    const size_t total = updater.getTotalSize();
    percent = total ? static_cast<int>(static_cast<unsigned long long>(updater.getProcessedSize()) * 100 / total) : 0;
    // Repaint every 2% at most: each one drives the panel.
    if (percent / 2 == static_cast<int>(lastUpdaterPercentage) / 2) return;
    lastUpdaterPercentage = static_cast<unsigned>(percent);
  }

  renderer.clearScreen();
  // Designs "SetUpdate" and "SetUpdating" (no title while installing).
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 state == UPDATE_IN_PROGRESS || state == FINISHED ? "" : tr(STR_FIRMWARE_UPDATE_TITLE), nullptr,
                 state != UPDATE_IN_PROGRESS && state != FINISHED);
  const freeink::ui::Rect area = screen_blocks::messageArea(renderer);
  screen_blocks::Message message;
  char percentText[8];
  const std::string latest = state == WAITING_CONFIRMATION ? updater.getLatestVersion() : std::string();
  const char* versions[] = {tr(STR_VERSION_CURRENT), CROSSPOINT_VERSION, tr(STR_VERSION_NEW), latest.c_str()};

  switch (state) {
    case WIFI_SELECTION:
    case CHECKING_FOR_UPDATE:
      message.title = tr(STR_CHECKING_UPDATE);
      screen_blocks::drawMessage(renderer, area, message);
      break;
    case WAITING_CONFIRMATION:
      message.title = tr(STR_OTA_AVAILABLE);
      message.large = true;
      message.details = versions;
      message.detailPairs = 2;
      message.detailsInRow = true;
      message.note = tr(STR_OTA_NOTE);
      screen_blocks::drawMessage(renderer, area, message, tr(STR_UPDATE_NOW), true, tr(STR_LATER));
      break;
    case UPDATE_IN_PROGRESS:
      snprintf(percentText, sizeof(percentText), "%d%%", percent);
      message.title = tr(STR_UPDATING);
      message.large = true;
      message.progressValue = percent;
      message.progressMax = 100;
      message.progressText = percentText;
      message.note = tr(STR_OTA_UPDATING_NOTE);
      screen_blocks::drawMessage(renderer, area, message);
      break;
    case NO_UPDATE:
      message.icon = &icon_status_success_56;
      message.title = tr(STR_NO_UPDATE);
      message.subtitle = CROSSPOINT_VERSION;
      message.large = true;
      screen_blocks::drawMessage(renderer, area, message, tr(STR_DONE));
      break;
    case FAILED:
      message.icon = &icon_status_alert_56;
      message.title = tr(STR_UPDATE_FAILED);
      message.body = failedDetail;
      message.large = true;
      screen_blocks::drawMessage(renderer, area, message, tr(STR_DONE));
      break;
    case FINISHED:
    case SHUTTING_DOWN:
      message.icon = &icon_status_success_56;
      message.title = tr(STR_UPDATE_COMPLETE);
      message.body = tr(STR_POWER_ON_HINT);
      message.large = true;
      screen_blocks::drawMessage(renderer, area, message);
      break;
  }
  renderer.displayBuffer();
}

void OtaUpdateActivity::runUpdateInstall() {
  LOG_DBG("OTA", "New update available, starting download...");
  {
    RenderLock lock(*this);
    state = UPDATE_IN_PROGRESS;
  }
  requestUpdateAndWait();
  const auto res = updater.installUpdate(
      [](void* ctx) {
        // immediate=true notifies the render task directly. The default deferred path only
        // sets a flag consumed at the end of ActivityManager::loop(), which never runs while
        // installUpdate() blocks this task.
        static_cast<OtaUpdateActivity*>(ctx)->requestUpdate(true);
      },
      this);

  if (res != OtaUpdater::OK) {
    LOG_DBG("OTA", "Update failed: %d", res);
    {
      RenderLock lock(*this);
      failedDetail = res == OtaUpdater::WRONG_DEVICE_ERROR ? tr(STR_FIRMWARE_WRONG_DEVICE) : nullptr;
      state = FAILED;
    }
    requestUpdate();
    return;
  }

  {
    RenderLock lock(*this);
    state = FINISHED;
  }
  requestUpdateAndWait();
  // Hold the completion screen briefly so the user sees it, then restart.
  delay(3000);
  {
    RenderLock lock(*this);
    state = SHUTTING_DOWN;
  }
}

void OtaUpdateActivity::loop() {
  if (state == WAITING_CONFIRMATION) {
    // Update now (Confirm) or Later (Back).
    const int tapped = tappedFootButton(2);
    if (tapped == 0 || mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      runUpdateInstall();
    } else if (tapped == 1 || mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      finish();
    }
    return;
  }

  if (state == FAILED || state == NO_UPDATE) {
    if (tappedFootButton(1) == 0 || mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      finish();
    }
    return;
  }

  if (state == SHUTTING_DOWN) {
    ESP.restart();
  }
}
