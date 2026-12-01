#include "DictionaryDownloadActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <cstdio>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"
#include "util/DictionaryRegistry.h"

namespace {
struct DictFile {
  const char* name;
  bool required;
};
// The .idx goes last: the registry lists a folder only once its index exists,
// so an interrupted download never shows up as a broken dictionary.
constexpr DictFile kFiles[] = {
    {"en-en.ifo", true},
    {"en-en.syn", false},
    {"en-en.dict.dz", true},
    {"en-en.idx", true},
};
constexpr int kFileCount = sizeof(kFiles) / sizeof(kFiles[0]);
constexpr unsigned long kRepaintMs = 5000;  // each repaint drives the panel again

std::string folderPath() { return std::string("/dictionaries/") + DictionaryDownloadActivity::FOLDER; }
}  // namespace

bool DictionaryDownloadActivity::anyDictionaryAvailable() {
  std::string basePath;
  if (SETTINGS.dictionaryName[0] != '\0' && DictionaryRegistry::resolveBasePath(SETTINGS.dictionaryName, basePath)) {
    return true;
  }
  std::vector<DictionaryEntry> found;
  DictionaryRegistry::discover(found);
  return !found.empty();
}

void DictionaryDownloadActivity::onEnter() {
  Activity::onEnter();
  state = State::PROMPT;
  requestUpdate();
}

void DictionaryDownloadActivity::onExit() {
  Activity::onExit();
  // Same as font downloads: a restart returns the heap Wi-Fi and TLS fragmented.
  if (usedWifi && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

bool DictionaryDownloadActivity::confirmed() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) return true;
  int x = 0;
  int y = 0;
  const auto& metrics = UITheme::getInstance().getMetrics();
  if (mappedInput.wasScreenTapped(x, y) && y > metrics.topPadding + metrics.headerHeight) {
    haptic_feedback::touchAction();
    return true;
  }
  return false;
}

void DictionaryDownloadActivity::loop() {
  switch (state) {
    case State::PROMPT:
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        onGoHome(HomeMenuItem::DICTIONARY);
      } else if (confirmed()) {
        startWifi();
      }
      return;
    case State::DOWNLOADING:
      if (startPending) {
        startPending = false;
        runDownload();
      }
      return;
    case State::DONE:
    case State::ERROR:
      if (mappedInput.wasReleased(MappedInputManager::Button::Back) || confirmed()) {
        onGoHome(HomeMenuItem::DICTIONARY);
      }
      return;
    case State::WIFI:
      return;
  }
}

void DictionaryDownloadActivity::startWifi() {
  state = State::WIFI;
  usedWifi = true;
  WiFi.mode(WIFI_STA);
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) {
    LOG_ERR("DICT", "OOM: Wi-Fi selection");
    state = State::ERROR;
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(wifi), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      onGoHome(HomeMenuItem::DICTIONARY);
      return;
    }
    {
      RenderLock lock(*this);
      state = State::DOWNLOADING;
      startPending = true;
      fileIndex = 0;
      fileCount = kFileCount;
    }
    requestUpdate();
  });
}

void DictionaryDownloadActivity::runDownload() {
  const std::string dir = folderPath();
  Storage.mkdir(dir.c_str());

  bool ok = true;
  for (int i = 0; i < kFileCount && ok; ++i) {
    {
      RenderLock lock(*this);
      fileIndex = i + 1;
      fileDone = 0;
      fileTotal = 0;
    }
    requestUpdateAndWait();

    const std::string url = std::string(MRCD_DICTIONARY_URL) + kFiles[i].name;
    const std::string dest = dir + "/" + kFiles[i].name;
    const auto result = HttpDownloader::downloadToFile(
        url, dest,
        [this](const size_t done, const size_t total) {
          fileDone = done;
          fileTotal = total;
          mappedInput.update(true);
          if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
            cancelRequested = true;
          }
          if (millis() - lastRepaintMs >= kRepaintMs) {
            lastRepaintMs = millis();
            requestUpdate(true);
          }
        },
        // GitHub redirects release assets to its CDN; follow it over plain HTTP
        // so the bulk transfer skips a second TLS session (heap on the C3).
        &cancelRequested, "", "", /*headers=*/{}, /*downgradeRedirectsToHttp=*/true);

    if (result == HttpDownloader::OK) continue;
    if (!kFiles[i].required && result == HttpDownloader::HTTP_ERROR) {
      LOG_INF("DICT", "Optional %s not available", kFiles[i].name);
      continue;
    }
    LOG_ERR("DICT", "Download of %s failed (%d)", kFiles[i].name, static_cast<int>(result));
    ok = false;
  }

  if (ok) {
    snprintf(SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName), "%s", FOLDER);
    SETTINGS.saveToFile();
  } else {
    // A partial set would fail every lookup; the index (written last) is the
    // file that makes the folder count as a dictionary.
    Storage.remove((dir + "/en-en.idx").c_str());
  }
  {
    RenderLock lock(*this);
    state = ok ? State::DONE : State::ERROR;
  }
  requestUpdate(true);
}

void DictionaryDownloadActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_DICTIONARY), nullptr,
                 false);

  const int bigLh = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallLh = renderer.getLineHeight(SMALL_FONT_ID);
  int y = renderer.getScreenHeight() / 2 - bigLh - smallLh;
  const auto lines = [&](const char* big, const char* small, const char* hint) {
    renderer.drawCenteredText(UI_12_FONT_ID, y, big, true, EpdFontFamily::BOLD);
    y += bigLh + 8;
    if (small) {
      renderer.drawCenteredText(SMALL_FONT_ID, y, small);
      y += smallLh + 24;
    }
    if (hint) renderer.drawCenteredText(SMALL_FONT_ID, y, hint);
  };

  switch (state) {
    case State::PROMPT:
    case State::WIFI:
      lines(tr(STR_DICT_DOWNLOAD_NAME), tr(STR_DICT_DOWNLOAD_SIZE), tr(STR_DICT_DOWNLOAD_START));
      break;
    case State::DOWNLOADING: {
      char fileLine[48];
      snprintf(fileLine, sizeof(fileLine), tr(STR_DICT_DOWNLOAD_FILE), fileIndex, fileCount);
      char sizeLine[48];
      if (fileTotal > 0) {
        snprintf(sizeLine, sizeof(sizeLine), "%u / %u MB", static_cast<unsigned>(fileDone >> 20),
                 static_cast<unsigned>(fileTotal >> 20));
      } else {
        snprintf(sizeLine, sizeof(sizeLine), "%s", tr(STR_DOWNLOADING));
      }
      lines(fileLine, sizeLine, nullptr);
      // A thin bar for the current file.
      const int barW = pageWidth - 2 * 48;
      const int barY = y + 8;
      renderer.drawRect(48, barY, barW, 6, true);
      if (fileTotal > 0) {
        const int fill = static_cast<int>(static_cast<unsigned long long>(barW) * fileDone / fileTotal);
        renderer.fillRect(48, barY, fill, 6, true);
      }
      break;
    }
    case State::DONE:
      lines(tr(STR_DICT_INSTALLED), tr(STR_DICT_DOWNLOAD_NAME), tr(STR_DICT_DOWNLOAD_FINISH));
      break;
    case State::ERROR:
      lines(tr(STR_DOWNLOAD_FAILED), tr(STR_DICT_DOWNLOAD_RETRY), tr(STR_DICT_DOWNLOAD_FINISH));
      break;
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
