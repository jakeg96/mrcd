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
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "components/icons/statusIcons56.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"
#include "util/DictionaryRegistry.h"

namespace fui = freeink::ui;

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

// "31" or "4.2": whole megabytes from 10 MB up, one decimal below.
void formatMb(char* out, const size_t size, const size_t bytes) {
  const unsigned tenths = static_cast<unsigned>((static_cast<unsigned long long>(bytes) * 10 + (1 << 19)) >> 20);
  if (tenths >= 100) {
    snprintf(out, size, "%u", (tenths + 5) / 10);
  } else {
    snprintf(out, size, "%u.%u", tenths / 10, tenths % 10);
  }
}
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
  hadDictionary = anyDictionaryAvailable();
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

int DictionaryDownloadActivity::tappedFootButton(const int count) {
  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return -1;
  const fui::Rect area = screen_blocks::messageArea(renderer);
  for (int i = 0; i < count; ++i) {
    const fui::Rect button = screen_blocks::footButtonRect(renderer, area, i, count);
    if (x >= button.x && x < button.right() && y >= button.y && y < button.bottom()) {
      haptic_feedback::touchAction();
      return i;
    }
  }
  return -1;
}

void DictionaryDownloadActivity::loop() {
  const bool back = mappedInput.wasReleased(MappedInputManager::Button::Back);
  const bool confirm = mappedInput.wasReleased(MappedInputManager::Button::Confirm);
  switch (state) {
    case State::PROMPT:
      if (back) {
        onGoHome(HomeMenuItem::DICTIONARY);
      } else if (confirm || tappedFootButton(1) == 0) {
        startWifi();
      }
      return;
    case State::DOWNLOADING:
      if (startPending) {
        startPending = false;
        runDownload();
        if (cancelRequested) onGoHome(HomeMenuItem::DICTIONARY);
      }
      return;
    case State::DONE:
      if (back || confirm || tappedFootButton(1) == 0) onGoHome(HomeMenuItem::DICTIONARY);
      return;
    case State::ERROR: {
      const int tapped = tappedFootButton(2);
      if (confirm || tapped == 0) {
        startWifi();
      } else if (back || tapped == 1) {
        onGoHome(HomeMenuItem::DICTIONARY);
      }
      return;
    }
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
          if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture() ||
              tappedFootButton(1) == 0) {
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
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_DICTIONARY), nullptr, false);

  // Designs "DictDownload" and "DictDownloading".
  const fui::Rect area = screen_blocks::messageArea(renderer);
  screen_blocks::Message message;
  message.semiboldTitle = true;
  char subtitle[96];
  char amount[48];
  switch (state) {
    case State::PROMPT:
    case State::WIFI:
      message.title = hadDictionary ? tr(STR_DICT_DOWNLOAD) : tr(STR_DICT_NONE_TITLE);
      message.body = hadDictionary ? nullptr : tr(STR_DICT_NONE_DESC);
      message.cardTitle = tr(STR_DICT_DOWNLOAD_NAME);
      message.cardBody = tr(STR_DICT_DOWNLOAD_SIZE);
      screen_blocks::drawMessage(renderer, area, message, tr(STR_DOWNLOAD));
      break;
    case State::DOWNLOADING: {
      char file[32];
      snprintf(file, sizeof(file), tr(STR_DICT_DOWNLOAD_FILE), fileIndex, fileCount);
      snprintf(subtitle, sizeof(subtitle), "%s \xC2\xB7 %s", tr(STR_DICT_DOWNLOAD_NAME), file);
      message.title = tr(STR_DOWNLOADING);
      message.body = subtitle;
      // The bar follows the current file; the total is unknown until its
      // headers arrive.
      message.progressMax = 1000;
      if (fileTotal > 0) {
        message.progressValue = static_cast<int32_t>(static_cast<unsigned long long>(fileDone) * 1000 / fileTotal);
        char done[12];
        char total[12];
        formatMb(done, sizeof(done), fileDone);
        formatMb(total, sizeof(total), fileTotal);
        snprintf(amount, sizeof(amount), tr(STR_AMOUNT_OF_MB), done, total);
        message.progressText = amount;
      }
      screen_blocks::drawMessage(renderer, area, message, tr(STR_CANCEL), false);
      break;
    }
    case State::DONE:
      message.icon = &icon_status_success_56;
      message.title = tr(STR_DICT_INSTALLED);
      message.body = tr(STR_DICT_DOWNLOAD_NAME);
      screen_blocks::drawMessage(renderer, area, message, tr(STR_DONE));
      break;
    case State::ERROR:
      message.icon = &icon_status_alert_56;
      message.title = tr(STR_DOWNLOAD_FAILED);
      message.body = tr(STR_DICT_DOWNLOAD_RETRY);
      screen_blocks::drawMessage(renderer, area, message, tr(STR_RETRY), true, tr(STR_CANCEL));
      break;
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
