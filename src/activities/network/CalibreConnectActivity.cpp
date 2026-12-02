#include "CalibreConnectActivity.h"

#include <ESPmDNS.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <WiFi.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "WifiSelectionActivity.h"
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/icons/statusIcons56.h"
#include "fontIds.h"
#include "util/TaskWatchdog.h"

namespace {
constexpr const char* HOSTNAME = "crosspoint";
}  // namespace

void CalibreConnectActivity::onEnter() {
  Activity::onEnter();

  requestUpdate();
  state = CalibreConnectState::WIFI_SELECTION;
  connectedIP.clear();
  connectedSSID.clear();
  lastHandleClientTime = 0;
  lastProgressReceived = 0;
  lastProgressTotal = 0;
  currentUploadName.clear();
  lastCompleteName.clear();
  lastCompleteAt = 0;
  lastProcessedCompleteAt = 0;
  exitRequested = false;

  if (WiFi.status() != WL_CONNECTED) {
    startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                           [this](const ActivityResult& result) {
                             if (!result.isCancelled) {
                               const auto& wifi = std::get<WifiResult>(result.data);
                               connectedIP = wifi.ip;
                               connectedSSID = wifi.ssid;
                             }
                             onWifiSelectionComplete(!result.isCancelled);
                           });
  } else {
    connectedIP = WiFi.localIP().toString().c_str();
    connectedSSID = WiFi.SSID().c_str();
    startWebServer();
  }
}

void CalibreConnectActivity::onExit() {
  Activity::onExit();

  webServer.reset();
  MDNS.end();

  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void CalibreConnectActivity::onWifiSelectionComplete(const bool connected) {
  if (!connected) {
    finish();
    return;
  }

  startWebServer();
}

void CalibreConnectActivity::startWebServer() {
  state = CalibreConnectState::SERVER_STARTING;
  requestUpdate();

  MDNS.end();
  if (MDNS.begin(HOSTNAME)) {
    // mDNS is optional for the Calibre plugin but still helpful for users.
    LOG_DBG("CAL", "mDNS started: http://%s.local/", HOSTNAME);
  }

  webServer.reset(new CrossPointWebServer());
  webServer->begin(renderer);

  if (webServer->isRunning()) {
    state = CalibreConnectState::SERVER_RUNNING;
    requestUpdate();
  } else {
    state = CalibreConnectState::ERROR;
    requestUpdate();
  }
}

void CalibreConnectActivity::loop() {
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    exitRequested = true;
  }

  if (webServer && webServer->isRunning()) {
    const unsigned long timeSinceLastHandleClient = millis() - lastHandleClientTime;
    if (lastHandleClientTime > 0 && timeSinceLastHandleClient > 100) {
      LOG_DBG("CAL", "WARNING: %lu ms gap since last handleClient", timeSinceLastHandleClient);
    }

    resetTaskWatchdogIfSubscribed();
    constexpr int MAX_ITERATIONS = 80;
    for (int i = 0; i < MAX_ITERATIONS && webServer->isRunning(); i++) {
      webServer->handleClient();
      if ((i & 0x07) == 0x07) {
        resetTaskWatchdogIfSubscribed();
      }
      if ((i & 0x0F) == 0x0F) {
        yield();
        if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
          exitRequested = true;
          break;
        }
      }
    }
    lastHandleClientTime = millis();

    const auto status = webServer->getWsUploadStatus();
    bool changed = false;
    if (status.inProgress) {
      if (status.received != lastProgressReceived || status.total != lastProgressTotal ||
          status.filename != currentUploadName) {
        lastProgressReceived = status.received;
        lastProgressTotal = status.total;
        currentUploadName = status.filename;
        changed = true;
      }
    } else if (lastProgressReceived != 0 || lastProgressTotal != 0) {
      lastProgressReceived = 0;
      lastProgressTotal = 0;
      currentUploadName.clear();
      changed = true;
    }
    // Only update lastCompleteAt if the server has a NEW value (not one we already processed)
    // This prevents restoring an old value after the 6s timeout clears it
    if (status.lastCompleteAt != 0 && status.lastCompleteAt != lastProcessedCompleteAt) {
      lastCompleteAt = status.lastCompleteAt;
      lastCompleteName = status.lastCompleteName;
      lastProcessedCompleteAt = status.lastCompleteAt;  // Mark this value as processed
      lastReceivedName = lastCompleteName;
      ++receivedCount;
      changed = true;
    }
    if (lastCompleteAt > 0 && (millis() - lastCompleteAt) >= 6000) {
      lastCompleteAt = 0;
      lastCompleteName.clear();
      // Note: we DON'T reset lastProcessedCompleteAt here, so we won't re-process the old server value
      changed = true;
    }
    // Upload progress changes on every chunk, and each fast repaint drives the
    // screen's black pixels again; repaint at most every kMinRepaintMs.
    constexpr unsigned long kMinRepaintMs = 5000;
    if (changed) repaintPending = true;
    if (repaintPending && millis() - lastRepaintAt >= kMinRepaintMs) {
      repaintPending = false;
      lastRepaintAt = millis();
      requestUpdate();
    }
  }

  if (exitRequested) {
    finish();
    return;
  }
}

void CalibreConnectActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_CALIBRE_WIRELESS));

  if (state == CalibreConnectState::SERVER_RUNNING) {
    renderServerRunning();
  } else {
    screen_blocks::Message message;
    if (state == CalibreConnectState::ERROR) {
      message.icon = &icon_status_alert_56;
      message.title = tr(STR_CONNECTION_FAILED);
      message.large = true;
    } else {
      message.title = tr(STR_CALIBRE_STARTING);
    }
    screen_blocks::drawMessage(renderer, screen_blocks::messageArea(renderer), message);
  }
  renderer.displayBuffer();
}

// Design "Calibre": numbered steps under the header, a note, and the
// receiving card at the foot.
void CalibreConnectActivity::renderServerRunning() const {
  namespace fui = freeink::ui;
  constexpr int16_t STEPS_TOP = 28;
  constexpr int16_t STEP_GAP = 18;
  constexpr int16_t NUMBER_WIDTH = 20;
  constexpr int16_t NUMBER_GAP = 16;
  constexpr int16_t NOTE_GAP = 20;
  constexpr int16_t CARD_PADDING = 20;
  constexpr int16_t CARD_GAP = 10;
  constexpr int16_t FOOT = 40;  // card bottom above the screen edge
  constexpr int16_t BAR = 6;

  const auto& metrics = UITheme::getInstance().getMetrics();
  fui::GfxRendererTarget target = makeUiTarget(renderer);
  const int16_t side = static_cast<int16_t>(metrics.contentSidePadding);
  const int16_t width = static_cast<int16_t>(renderer.getScreenWidth() - 2 * side);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);

  fui::TextStyle number;
  number.font = fui::GfxRendererTarget::FONT_TITLE;
  number.bold = true;
  fui::TextStyle step;
  step.font = fui::GfxRendererTarget::FONT_SMALL;
  step.maxLines = 3;
  fui::TextStyle note;
  note.font = fui::GfxRendererTarget::FONT_LABEL;
  note.maxLines = 2;

  int16_t y = static_cast<int16_t>(metrics.topPadding + metrics.headerHeight + STEPS_TOP);
  const int16_t textX = static_cast<int16_t>(side + NUMBER_WIDTH + NUMBER_GAP);
  const int16_t textW = static_cast<int16_t>(width - NUMBER_WIDTH - NUMBER_GAP);
  const char* const steps[] = {tr(STR_CALIBRE_STEP_1), tr(STR_CALIBRE_STEP_2), tr(STR_CALIBRE_STEP_3)};
  const int16_t numberH = target.lineHeight(number.font);
  const int16_t stepLineH = target.lineHeight(step.font);
  for (int i = 0; i < 3; ++i) {
    const char digit[2] = {static_cast<char>('1' + i), '\0'};
    // The larger numeral shares the first line's baseline, roughly.
    target.text(fui::Rect{side, static_cast<int16_t>(y - (numberH - stepLineH)), NUMBER_WIDTH, numberH}, digit, number);
    const int16_t h = std::max(stepLineH, fui::measureWrappedText(target, steps[i], step, textW).height);
    fui::drawText(target, fui::Rect{textX, y, textW, h}, steps[i], step);
    y = static_cast<int16_t>(y + h + STEP_GAP);
  }
  y = static_cast<int16_t>(y - STEP_GAP + NOTE_GAP);
  fui::drawText(target, fui::Rect{side, y, width, target.lineHeight(note.font)}, tr(STR_CALIBRE_KEEP_OPEN), note);

  const bool receiving = lastProgressTotal > 0 && lastProgressReceived <= lastProgressTotal;
  if (!receiving && receivedCount == 0) return;

  fui::TextStyle caption = note;
  caption.bold = true;
  caption.maxLines = 1;
  fui::TextStyle count = note;
  count.align = fui::TextAlign::Right;
  count.maxLines = 1;
  fui::TextStyle name;
  name.font = fui::GfxRendererTarget::FONT_SMALL;
  name.maxLines = 1;
  const int16_t smallH = target.lineHeight(note.font);
  const int16_t nameH = target.lineHeight(name.font);
  const int16_t cardH = static_cast<int16_t>(2 * CARD_PADDING + smallH + CARD_GAP + nameH +
                                             (receiving ? 2 * CARD_GAP + BAR + smallH : 0));
  const fui::Rect card{side, static_cast<int16_t>(renderer.getScreenHeight() - FOOT - cardH), width, cardH};
  target.stroke(card, ink, 2, 16);

  const int16_t innerX = static_cast<int16_t>(card.x + CARD_PADDING);
  const int16_t innerW = static_cast<int16_t>(card.width - 2 * CARD_PADDING);
  y = static_cast<int16_t>(card.y + CARD_PADDING);
  // Uppercase ASCII caption, as in the design; other scripts pass through.
  char label[32];
  snprintf(label, sizeof(label), "%s", receiving ? tr(STR_RECEIVING) : tr(STR_RECEIVED));
  for (char* c = label; *c; ++c) {
    if (*c >= 'a' && *c <= 'z') *c = static_cast<char>(*c - 'a' + 'A');
  }
  target.text(fui::Rect{innerX, y, innerW, smallH}, label, caption);
  if (receivedCount > 0) {
    char received[32];
    snprintf(received, sizeof(received), tr(STR_RECEIVED_COUNT), receivedCount);
    target.text(fui::Rect{innerX, y, innerW, smallH}, received, count);
  }
  y = static_cast<int16_t>(y + smallH + CARD_GAP);
  const std::string& file = receiving ? currentUploadName : lastReceivedName;
  target.text(fui::Rect{innerX, y, innerW, nameH}, file.c_str(), name);
  if (!receiving) return;

  y = static_cast<int16_t>(y + nameH + CARD_GAP);
  target.fill(fui::Rect{innerX, y, innerW, BAR}, fui::Paint::dither(fui::Color::LightGray), BAR / 2);
  const int16_t fill = static_cast<int16_t>(
      std::max<long long>(BAR, static_cast<long long>(innerW) * lastProgressReceived / lastProgressTotal));
  target.fill(fui::Rect{innerX, y, std::min(fill, innerW), BAR}, ink, BAR / 2);
  y = static_cast<int16_t>(y + BAR + CARD_GAP);
  // "1.20 of 1.94 MB": two decimals, as the files are small.
  const auto mb = [](char* out, const size_t size, const size_t bytes) {
    const unsigned hundredths = static_cast<unsigned>((static_cast<unsigned long long>(bytes) * 100 + (1 << 19)) >> 20);
    snprintf(out, size, "%u.%02u", hundredths / 100, hundredths % 100);
  };
  char done[12];
  char total[12];
  char amount[40];
  mb(done, sizeof(done), lastProgressReceived);
  mb(total, sizeof(total), lastProgressTotal);
  snprintf(amount, sizeof(amount), tr(STR_AMOUNT_OF_MB), done, total);
  target.text(fui::Rect{innerX, y, innerW, smallH}, amount, note);
}
