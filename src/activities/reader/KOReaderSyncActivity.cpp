#include "KOReaderSyncActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <esp_wifi.h>

#include <algorithm>
#include <cassert>

#include "Epub/Section.h"
#include "EpubReaderUtils.h"
#include "KOReaderCredentialStore.h"
#include "MappedInputManager.h"
#include "ProgressComparison.h"
#include "ReaderUtils.h"
#include "SilentRestart.h"
#include "activities/ActivityManager.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/icons/statusIcons56.h"
#include "fontIds.h"
#include "network/WifiPowerSaveGuard.h"
#include "sync/SyncEngine.h"

namespace fui = freeink::ui;

namespace {
// One action id for both interactive states: the compare rows (SHOWING_RESULT)
// and the upload button (NO_REMOTE_PROGRESS) never coexist, so state
// disambiguates them in the handler.
constexpr fui::ActionId ACTION_ROW = 1;
}  // namespace

KOReaderSyncActivity::KOReaderSyncActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           const std::string& epubPath, CrossPointPosition localPosition,
                                           SavedProgressPosition localKoPos, std::string localChapterName)
    : Activity("KOReaderSync", renderer, mappedInput),
      UiAppHost(renderer),
      epubPath(epubPath),
      localChapterName(std::move(localChapterName)),
      localPosition(localPosition),
      remoteProgress{},
      remotePosition{},
      localProgress(std::move(localKoPos)) {}

void KOReaderSyncActivity::ensureEpubLoaded() {
  if (!epub) {
    LOG_DBG("KOSync", "Loading epub for progress mapping (heap: %u)", (unsigned)ESP.getFreeHeap());
    epub = std::make_shared<Epub>(epubPath, "/.crosspoint");
    epub->setupCacheDir();
    // Load metadata only (no CSS needed for progress mapping, don't rebuild if cache is missing).
    if (!epub->load(false, true)) {
      LOG_ERR("KOSync", "Failed to load epub for progress mapping");
      epub.reset();
      return;
    }
    LOG_DBG("KOSync", "Epub loaded (heap: %u)", (unsigned)ESP.getFreeHeap());
  }
}

void KOReaderSyncActivity::saveProgressAndReturn(int spineIndex, int page) {
  // epub is guaranteed non-null here: ensureEpubLoaded() was called in performSync() before
  // SHOWING_RESULT state is entered, and this method is only called from that state.
  assert(epub);
  std::optional<uint32_t> offset;
  if (remotePosition.hasVisibleTextOffset && remotePosition.spineIndex == spineIndex) {
    offset = remotePosition.visibleTextOffset;
  }
  if (!EpubReaderUtils::saveProgress(*epub, spineIndex, page, 0, offset)) {
    {
      RenderLock lock(*this);
      state = SYNC_FAILED;
      statusMessage = tr(STR_SAVE_PROGRESS_FAILED);
    }
    requestUpdate(true);
    return;
  }
  returnToReader();
}

void KOReaderSyncActivity::returnToReader() { activityManager.goToReader(epubPath); }

bool KOReaderSyncActivity::smartSyncEnabled() const {
  return KOREADER_STORE.getSyncBehavior() == KOReaderSyncBehavior::SMART;
}

void KOReaderSyncActivity::markAutoReturn() { autoReturnAt = millis() + AUTO_RETURN_DELAY_MS; }

void KOReaderSyncActivity::completeAlreadySynced() {
  {
    RenderLock lock(*this);
    state = SYNC_COMPLETE;
  }
  markAutoReturn();
  requestUpdate(true);
}

void KOReaderSyncActivity::onWifiSelectionComplete(const bool success) {
  if (!success) {
    LOG_DBG("KOSync", "WiFi connection failed, exiting");
    returnToReader();
    return;
  }

  LOG_DBG("KOSync", "WiFi connected, starting sync");

  // Keep the station fully awake for the short sync transaction. The web server
  // does the same because ESP32 modem sleep can introduce multi-second network
  // stalls that surface as HTTP timeouts. WiFi is torn down when this activity exits.
  WiFi.setSleep(false);
  LOG_DBG("KOSync", "WiFi sleep disabled for sync");

  {
    RenderLock lock(*this);
    state = SYNCING;
    statusMessage = tr(STR_CALC_HASH);
  }
  requestUpdate(true);

  // KOSync requests from CrossPoint do not include a client timestamp.
  performSync();
}

void KOReaderSyncActivity::performSync() {
  WifiPowerSaveGuard psGuard;
  // One status line covers the whole exchange: rendering is locked on C3 while it runs.
  {
    RenderLock lock(*this);
    statusMessage = KOREADER_STORE.getSyncClippings() ? tr(STR_SYNCING_CLIPPINGS) : tr(STR_FETCH_PROGRESS);
  }
  requestUpdateAndWait();

  syncEngine::Pull pull = syncEngine::pull(epubPath, smartSyncEnabled());
  documentHash = pull.documentHash;
  if (documentHash.empty() || !pull.extensionsSynced) {
    {
      RenderLock lock(*this);
      state = SYNC_FAILED;
      statusMessage = documentHash.empty() ? tr(STR_HASH_FAILED) : tr(STR_CLIPPING_SYNC_FAILED);
    }
    requestUpdate(true);
    return;
  }
  const std::string primaryHash = documentHash;
  const KOReaderSyncClient::Error result = pull.result;
  remoteProgress = std::move(pull.remote);
  const bool hasAlternateProgress = pull.alternate.has_value();
  KOReaderProgress alternateProgress;
  if (hasAlternateProgress) alternateProgress = std::move(*pull.alternate);
  LOG_DBG("KOSync", "Remote: result=%d doc=%s local=%.6f remote=%.6f xpath=%s", result, documentHash.c_str(),
          localProgress.percentage, remoteProgress.percentage, remoteProgress.progress.c_str());

  if (result == KOReaderSyncClient::NOT_FOUND) {
    if (smartSyncEnabled()) {
      LOG_DBG("KOSync", "Smart sync: no remote progress found for known document hashes; uploading local %.6f",
              localProgress.percentage);
      performUpload();
      return;
    }

    // No remote progress - offer to upload
    {
      RenderLock lock(*this);
      state = NO_REMOTE_PROGRESS;
      hasRemoteProgress = false;
    }
    requestUpdate(true);
    return;
  }

  if (result != KOReaderSyncClient::OK) {
    {
      RenderLock lock(*this);
      state = SYNC_FAILED;
      statusMessage = KOReaderSyncClient::errorString(result);
    }
    requestUpdate(true);
    return;
  }

  // Epub was released before sync to free RAM for the TLS handshake — reload it now.
  hasRemoteProgress = true;
  ensureEpubLoaded();
  if (!epub) {
    {
      RenderLock lock(*this);
      state = SYNC_FAILED;
      statusMessage = "";
    }
    requestUpdate(true);
    return;
  }

  {
    RenderLock lock;
    GfxRenderer::FrameBufferLoan loan(renderer);

    const auto mapRemoteProgress = [&](const KOReaderProgress& progress) {
      // The standard KOReader progress XPath is the authoritative content anchor.
      // The CrossPoint server's existing rich page hints remain a legacy fallback.
      const SavedProgressPosition koPos = {progress.progress, progress.percentage};
      CrossPointPosition mapped =
          ProgressMapper::toCrossPoint(epub, koPos, renderer, localPosition.spineIndex, localPosition.totalPages);
      if (!mapped.hasVisibleTextOffset && progress.position.has_value()) {
        // toCrossPoint above already tried koPos.xpath; if the rich position carries the same XPath,
        // tell fromRichPosition to skip re-resolving it and use its page hints directly.
        const bool sameXPath = progress.position->xpath == progress.progress;
        if (const auto richMapped = ProgressMapper::fromRichPosition(epub, *progress.position, renderer, sameXPath)) {
          mapped = *richMapped;
        }
      }
      return mapped;
    };

    remotePosition = mapRemoteProgress(remoteProgress);
    if (hasAlternateProgress) {
      const CrossPointPosition alternatePosition = mapRemoteProgress(alternateProgress);
      if (selectRemoteRecord(remotePosition, remoteProgress.percentage, alternatePosition,
                             alternateProgress.percentage) == RemoteRecordChoice::Alternate) {
        remoteProgress = std::move(alternateProgress);
        remotePosition = alternatePosition;
        LOG_DBG("KOSync", "Selected alternate remote record after mapped-position comparison");
      } else {
        LOG_DBG("KOSync", "Kept primary remote record after mapped-position comparison");
      }
    }
  }

  const ProgressComparison comparison =
      compareProgress(localPosition, localProgress.percentage, remotePosition, remoteProgress.percentage);
  if (smartSyncEnabled()) {
    LOG_DBG("KOSync", "Smart decision: doc=%s result=%d local=%.6f remote=%.6f remoteXpath=%s mapped=%d/%d",
            primaryHash.c_str(), static_cast<int>(comparison), localProgress.percentage, remoteProgress.percentage,
            remoteProgress.progress.c_str(), remotePosition.spineIndex, remotePosition.pageNumber);
    switch (comparison) {
      case ProgressComparison::Synchronized:
        completeAlreadySynced();
        return;
      case ProgressComparison::LocalAhead:
        performUpload();
        return;
      case ProgressComparison::RemoteAhead:
        saveProgressAndReturn(remotePosition.spineIndex, remotePosition.pageNumber);
        return;
      case ProgressComparison::Unknown:
        LOG_DBG("KOSync", "Smart sync comparison unknown; opening manual selection");
        break;
    }
  }

  // localProgress was pre-computed in EpubReaderActivity before the Epub was released.
  {
    RenderLock lock(*this);
    state = SHOWING_RESULT;

    selectedOption = comparison == ProgressComparison::LocalAhead ? 1 : 0;
  }
  requestUpdate(true);
}

void KOReaderSyncActivity::performUpload() {
  {
    RenderLock lock(*this);
    state = UPLOADING;
    statusMessage = tr(STR_UPLOAD_PROGRESS);
  }
  requestUpdateAndWait();

  // The Epub is released before the sync network calls and is only reloaded on the
  // remote-progress path (performSync). When uploading from NO_REMOTE_PROGRESS the
  // Epub is still null, so reload it here for the metadata.
  if (KOREADER_STORE.getSendMetadata()) ensureEpubLoaded();
  // localProgress was pre-computed in EpubReaderActivity before the Epub was released.
  const KOReaderProgress progress =
      syncEngine::localProgress(documentHash, epubPath, epub.get(), localPosition, localProgress);

  // Release the Epub before the network call so the TLS handshake has enough free heap
  // (consistent with the release-before-sync pattern in performSync); nothing below needs it.
  epub.reset();

  KOReaderSyncClient::Error result;
  {
    // Restore power-save before esp_wifi_stop below; set_ps on a stopped radio fails.
    WifiPowerSaveGuard psGuard;
    result = syncEngine::push(progress);
  }

  // Drop the radio while user reads the result; full teardown happens at silent reboot.
  esp_wifi_stop();

  if (result != KOReaderSyncClient::OK) {
    {
      RenderLock lock(*this);
      state = SYNC_FAILED;
      statusMessage = KOReaderSyncClient::errorString(result);
    }
    requestUpdate();
    return;
  }

  {
    RenderLock lock(*this);
    state = UPLOAD_COMPLETE;
  }
  markAutoReturn();
  requestUpdate(true);
}

void KOReaderSyncActivity::onEnter() {
  Activity::onEnter();
  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);

  resetUi();
  app.on(ACTION_ROW, &KOReaderSyncActivity::onResultRow, this);
  app.setScreen(&KOReaderSyncActivity::resultScreen, this);

  // Check for credentials first.
  if (!KOREADER_STORE.hasCredentials()) {
    state = NO_CREDENTIALS;
    requestUpdate();
    return;
  }

  // Past this point every path uses WiFi.
  wifiActivated = true;

  // Check if already connected (e.g. from settings page auth)
  if (WiFi.status() == WL_CONNECTED) {
    LOG_DBG("KOSync", "Already connected to WiFi");
    onWifiSelectionComplete(true);
    return;
  }

  // Launch WiFi selection subactivity
  LOG_DBG("KOSync", "Launching WifiSelectionActivity...");
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifiSelectionComplete(!result.isCancelled); });
}

void KOReaderSyncActivity::onExit() {
  Activity::onExit();

  if (wifiActivated) {
    WiFi.disconnect(false);
    delay(30);
    silentRestartToReader();
  }
}

void KOReaderSyncActivity::chooseResultOption() {
  if (selectedOption == 0) {
    saveProgressAndReturn(remotePosition.spineIndex, remotePosition.pageNumber);
  } else {
    performUpload();
  }
}

void KOReaderSyncActivity::startUpload() {
  if (documentHash.empty()) {
    documentHash = syncEngine::documentId(epubPath);
  }
  performUpload();
}

void KOReaderSyncActivity::onResultRow(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<KOReaderSyncActivity*>(user);
  // Activation leaves this screen (applies/uploads); drop the flash so it does
  // not ghost onto the next paint.
  self->app.clearTapFlash();
  if (self->state == SHOWING_RESULT) {
    if (event.value < 0 || event.value > 1) return;
    self->selectedOption = event.value;
    self->chooseResultOption();
  } else if (self->state == NO_REMOTE_PROGRESS) {
    self->startUpload();
  }
}

void KOReaderSyncActivity::resultScreen(UiScreen& screen, void* user) {
  static_cast<KOReaderSyncActivity*>(user)->buildResultScreen(screen);
}

void KOReaderSyncActivity::buildResultScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Side padding is 0 here (like the other FreeInkApp screens): the action list
  // supplies its own theme side padding, and the raw comparison text is indented
  // to line up with the list rows below (see labelIndent).
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  if (state == SHOWING_RESULT) {
    buildCompare(screen);
    return;
  }

  if (state == NO_REMOTE_PROGRESS) {
    screen_blocks::Message message;
    message.title = tr(STR_NO_REMOTE_MSG);
    message.semiboldTitle = true;
    message.body = tr(STR_UPLOAD_PROMPT);
    screen_blocks::MessageButton upload;
    upload.label = tr(STR_UPLOAD_LOCAL);
    upload.action = ACTION_ROW;
    screen_blocks::messageScreen(screen, message, upload, {}, true);
  }
}

// Design "SyncProgress": title and a line saying which copy is ahead, the
// two positions as cards side by side, and the two choices at the foot.
void KOReaderSyncActivity::buildCompare(UiScreen& screen) {
  constexpr int16_t SIDE = 32;
  constexpr int16_t CARD_GAP = 12;
  constexpr int16_t CARD_PAD_Y = 20;
  constexpr int16_t CARD_PAD_X = 12;
  constexpr int16_t LINE_GAP = 4;
  constexpr int16_t BLOCK_GAP = 24;
  constexpr int16_t TITLE_GAP = 6;

  auto& target = static_cast<fui::GfxRendererTarget&>(screen.target());
  const fui::Rect body = screen.body();
  const int16_t width = static_cast<int16_t>(body.width - 2 * SIDE);
  const int16_t x0 = static_cast<int16_t>(body.x + SIDE);

  // Chapter names (remote needs the lazily loaded Epub; local was computed
  // before the Epub was released).
  const int remoteTocIndex = epub->getTocIndexForSpineIndex(remotePosition.spineIndex);
  const std::string remoteChapter =
      remoteTocIndex >= 0 ? epub->getTocItem(remoteTocIndex).title
                          : std::string(tr(STR_SECTION_PREFIX)) + std::to_string(remotePosition.spineIndex + 1);
  std::string localChapter = localChapterName;
  if (localChapter.empty())
    localChapter = std::string(tr(STR_SECTION_PREFIX)) + std::to_string(localPosition.spineIndex + 1);

  struct Card {
    std::string caption;
    char percent[8];
    char page[24];
    const std::string* chapter;
  };
  Card cards[2];
  cards[0].caption = tr(STR_THIS_DEVICE);
  snprintf(cards[0].percent, sizeof(cards[0].percent), "%d%%",
           static_cast<int>(localProgress.percentage * 100.0f + 0.5f));
  snprintf(cards[0].page, sizeof(cards[0].page), tr(STR_PAGE_N), localPosition.pageNumber + 1);
  cards[0].chapter = &localChapter;
  cards[1].caption = remoteProgress.device.empty() ? tr(STR_REMOTE) : remoteProgress.device;
  snprintf(cards[1].percent, sizeof(cards[1].percent), "%d%%",
           static_cast<int>(remoteProgress.percentage * 100.0f + 0.5f));
  snprintf(cards[1].page, sizeof(cards[1].page), tr(STR_PAGE_N), remotePosition.pageNumber + 1);
  cards[1].chapter = &remoteChapter;
  for (Card& card : cards) {
    // Uppercase ASCII caption; other scripts pass through.
    for (char& c : card.caption) {
      if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
  }

  fui::TextStyle title;
  title.font = fui::GfxRendererTarget::FONT_TITLE;
  title.bold = true;
  title.align = fui::TextAlign::Center;
  fui::TextStyle small;
  small.font = fui::GfxRendererTarget::FONT_LABEL;
  small.align = fui::TextAlign::Center;
  small.maxLines = 2;
  fui::TextStyle caption = small;
  caption.bold = true;
  caption.maxLines = 1;
  fui::TextStyle line = small;
  line.maxLines = 1;
  fui::TextStyle percent = title;
  percent.bold = false;

  const char* subtitle =
      remoteProgress.percentage >= localProgress.percentage ? tr(STR_SYNC_REMOTE_AHEAD) : tr(STR_SYNC_REMOTE_BEHIND);
  const int16_t titleH = target.lineHeight(title.font);
  const int16_t subtitleH =
      std::max(target.lineHeight(small.font), fui::measureWrappedText(target, subtitle, small, width).height);
  const int16_t smallH = target.lineHeight(small.font);
  target.setFont(fui::GfxRendererTarget::FONT_TITLE, INTER_32_FONT_ID);
  const int16_t percentH = target.lineHeight(percent.font);
  target.setFont(fui::GfxRendererTarget::FONT_TITLE, uiScaleSpec().titleFontId);
  const int16_t cardH = static_cast<int16_t>(2 * CARD_PAD_Y + 3 * smallH + percentH + 3 * LINE_GAP);
  const int16_t blockH = static_cast<int16_t>(titleH + TITLE_GAP + subtitleH + BLOCK_GAP + cardH);

  const fui::Rect firstButton = screen_blocks::footButtonRect(renderer, body, 0, 2);
  const int16_t room = static_cast<int16_t>(firstButton.y - body.y);
  int16_t y = static_cast<int16_t>(body.y + std::max(0, (room - blockH) / 2));

  target.text(fui::Rect{x0, y, width, titleH}, tr(STR_SYNC_FOUND_TITLE), title);
  y = static_cast<int16_t>(y + titleH + TITLE_GAP);
  fui::drawText(target, fui::Rect{x0, y, width, subtitleH}, subtitle, small);
  y = static_cast<int16_t>(y + subtitleH + BLOCK_GAP);

  const int16_t cardW = static_cast<int16_t>((width - CARD_GAP) / 2);
  for (int i = 0; i < 2; ++i) {
    const Card& card = cards[i];
    const fui::Rect rect{static_cast<int16_t>(x0 + i * (cardW + CARD_GAP)), y, cardW, cardH};
    target.stroke(rect, fui::Paint::dither(fui::Color::LightGray), 1, 16);
    const int16_t innerX = static_cast<int16_t>(rect.x + CARD_PAD_X);
    const int16_t innerW = static_cast<int16_t>(rect.width - 2 * CARD_PAD_X);
    int16_t ty = static_cast<int16_t>(rect.y + CARD_PAD_Y);
    target.text(fui::Rect{innerX, ty, innerW, smallH}, card.caption.c_str(), caption);
    ty = static_cast<int16_t>(ty + smallH + LINE_GAP);
    target.setFont(fui::GfxRendererTarget::FONT_TITLE, INTER_32_FONT_ID);
    target.text(fui::Rect{innerX, ty, innerW, percentH}, card.percent, percent);
    target.setFont(fui::GfxRendererTarget::FONT_TITLE, uiScaleSpec().titleFontId);
    ty = static_cast<int16_t>(ty + percentH + LINE_GAP);
    target.text(fui::Rect{innerX, ty, innerW, smallH}, card.page, line);
    ty = static_cast<int16_t>(ty + smallH + LINE_GAP);
    target.text(fui::Rect{innerX, ty, innerW, smallH}, card.chapter->c_str(), line);
  }

  char goTo[48];
  snprintf(goTo, sizeof(goTo), tr(STR_GO_TO_PAGE_N), remotePosition.pageNumber + 1);
  const char* labels[2] = {goTo, tr(STR_UPLOAD_THIS_PROGRESS)};
  for (int i = 0; i < 2; ++i) {
    fui::ButtonProps props;
    props.label = labels[i];
    props.action = ACTION_ROW;
    props.value = static_cast<int16_t>(i);
    props.styles = screen_blocks::buttonStyles(i == 0);
    props.radius = screen_blocks::BUTTON_RADIUS;
    props.text.font = fui::GfxRendererTarget::FONT_SMALL;
    props.text.bold = true;
    props.text.align = fui::TextAlign::Center;
    if (keyNavigated && selectedOption == i) props.state = fui::StateSelected;
    screen.button(props, screen_blocks::footButtonRect(renderer, body, i, 2));
  }
}

void KOReaderSyncActivity::render(RenderLock&&) {
  renderer.clearScreen();
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), tr(STR_SYNC_PROGRESS));

  if (state == SHOWING_RESULT || state == NO_REMOTE_PROGRESS) {
    // Rendered through the FreeInkApp (cards, buttons, tap flash).
    renderUi();
    renderer.displayBuffer();
    return;
  }

  screen_blocks::Message message;
  const char* button = nullptr;
  switch (state) {
    case NO_CREDENTIALS:
      message.title = tr(STR_NO_CREDENTIALS_MSG);
      message.body = tr(STR_KOREADER_SETUP_HINT);
      button = tr(STR_DONE);
      break;
    case UPLOAD_COMPLETE:
    case SYNC_COMPLETE:
      message.icon = &icon_status_success_56;
      message.title = state == UPLOAD_COMPLETE ? tr(STR_UPLOAD_SUCCESS) : tr(STR_ALREADY_SYNCED);
      message.large = true;
      button = tr(STR_DONE);
      break;
    case SYNC_FAILED:
      message.icon = &icon_status_alert_56;
      message.title = tr(STR_SYNC_FAILED_MSG);
      message.body = statusMessage.c_str();
      message.large = true;
      button = tr(STR_DONE);
      break;
    default:
      // Syncing, uploading, Wi-Fi: one status line.
      message.title = statusMessage.c_str();
      break;
  }
  screen_blocks::drawMessage(renderer, screen_blocks::messageArea(renderer), message, button);
  renderer.displayBuffer();
}

void KOReaderSyncActivity::loop() {
  if (state == NO_CREDENTIALS || state == SYNC_FAILED || state == UPLOAD_COMPLETE || state == SYNC_COMPLETE) {
    if (autoReturnAt != 0 && millis() >= autoReturnAt) {
      returnToReader();
      return;
    }
    int x = 0;
    int y = 0;
    // Done is the only button; any tap or key returns.
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y)) {
      returnToReader();
    }
    return;
  }

  if (state == SHOWING_RESULT) {
    // Touch goes through the FreeInkApp: render() registered the compare rows;
    // route the snapshot and let onResultRow apply/upload on tap.
    const auto route = routeTouch(mappedInput);
    if (route.routed && app.invalidated()) requestUpdate();
    if (route) return;  // dispatched to onResultRow

    // Navigate the two options with physical buttons.
    if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
        mappedInput.wasReleased(MappedInputManager::Button::Left) ||
        mappedInput.wasReleased(MappedInputManager::Button::Down) ||
        mappedInput.wasReleased(MappedInputManager::Button::Right)) {
      selectedOption = keyNavigated ? (selectedOption + 1) % 2 : 0;  // first press shows the selection
      keyNavigated = true;
      requestUpdate();
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      chooseResultOption();
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      returnToReader();
    }
    return;
  }

  if (state == NO_REMOTE_PROGRESS) {
    // Touch goes through the FreeInkApp: render() registered the upload button.
    const auto route = routeTouch(mappedInput);
    if (route.routed && app.invalidated()) requestUpdate();
    if (route) return;  // dispatched to onResultRow -> startUpload

    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      startUpload();
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      returnToReader();
    }
    return;
  }
}
