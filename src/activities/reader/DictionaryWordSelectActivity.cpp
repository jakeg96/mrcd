#include "DictionaryWordSelectActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstdio>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "DictionaryDefinitionActivity.h"
#include "activities/dictionary/DictionaryEntryActivity.h"
#include "components/UITheme.h"
#include "util/DictionaryRegistry.h"
#include "util/WiktionaryEntry.h"
#include "vocabulary/LookupHistory.h"

namespace {

constexpr unsigned long POPUP_DURATION_MS = 1500;

void indexBuildYield(void*) { vTaskDelay(1); }

}  // namespace

void DictionaryWordSelectActivity::onEnter() {
  Activity::onEnter();
  fontId = SETTINGS.getReaderFontId();
  lookupPending = true;
  popupMsg = StrId::STR_DICT_LOOKING_UP;
  popup = Popup::Busy;
  requestUpdate();
}

void DictionaryWordSelectActivity::performLookup() {
  {
    RenderLock lock;
    popupMsg = StrId::STR_DICT_LOOKING_UP;
    popup = Popup::Busy;
  }
  if (!dictOpenAttempted) {
    dictOpenAttempted = true;
    // A saved name that no longer matches a folder (the dictionary was re-copied
    // or renamed) falls back to the only dictionary on the card, if there is one.
    std::string basePath;
    if (!DictionaryRegistry::resolveBasePath(SETTINGS.dictionaryName, basePath)) {
      std::vector<DictionaryEntry> found;
      DictionaryRegistry::discover(found);
      if (found.size() == 1 && found[0].name.size() < sizeof(SETTINGS.dictionaryName)) {
        LOG_INF("DICT", "Dictionary '%s' not found; using '%s'", SETTINGS.dictionaryName, found[0].name.c_str());
        snprintf(SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName), "%s", found[0].name.c_str());
        SETTINGS.saveToFile();
      } else {
        dictMissing = true;
      }
    }
    dictOpenOk = !dictMissing && dict.open(SETTINGS.dictionaryName);
    // needsIndex() opens and validates the .qidx sidecar, so ask it once per
    // open rather than once per word: the answer only changes when we build
    // the sidecar ourselves, which is handled below.
    dictNeedsIndex = dictOpenOk && dict.needsIndex();
  }
  {
    RenderLock lock;
    popupMsg = dictNeedsIndex ? StrId::STR_DICT_INDEXING : StrId::STR_DICT_LOOKING_UP;
  }
  requestUpdateAndWait();  // paint the page + busy popup before blocking on SD

  bool ok = dictOpenOk;
  Dictionary::IndexResult indexResult = Dictionary::IndexResult::Ok;
  if (ok && dictNeedsIndex) {
    ok = dict.buildIndex(&indexBuildYield, nullptr, &indexResult);
    dictNeedsIndex = !ok;  // a successful build leaves the sidecar fresh; a failed one retries
  }

  std::string definition;
  std::string headword;
  Dictionary::LookupResult result = Dictionary::LookupResult::NotFound;
  const bool found = ok && dict.lookup(lookupText.c_str(), definition, headword, &result);

  if (found) {
    {
      RenderLock lock;
      popup = Popup::None;
      page.reset();
    }
    lookup_history::add(headword.empty() ? lookupText : headword);
    if (SETTINGS.vocabularyHistoryEnabled &&
        !VocabularyStore::append(vocabulary, lookupText, headword, definition, dict.definitionsAreHtml())) {
      LOG_ERR("VOCAB", "Could not save successful dictionary lookup");
    }
    // Wiktionary-style entries get the Light definition screen; other
    // dictionaries keep the general HTML/plain-text viewer.
    if (dict.definitionsAreHtml()) {
      wiktionary::Entry entry;
      if (wiktionary::parse(definition, entry)) {
        std::string().swap(definition);  // free the raw HTML before the new screen lays out
        auto view = makeUniqueNoThrow<DictionaryEntryActivity>(
            renderer, mappedInput, headword.empty() ? lookupText : headword, std::move(entry), showHistoryButton);
        if (view) {
          startActivityForResult(std::move(view), [this](const ActivityResult& result) {
            setResult(ActivityResult{result});
            finish();
          });
          return;
        }
        LOG_ERR("DICT", "OOM: entry view");
        popup = Popup::Error;
        popupMsg = StrId::STR_DICT_LOW_MEMORY;
        popupTime = millis();
        requestUpdate();
        return;
      }
    }
    auto activity = makeUniqueNoThrow<DictionaryDefinitionActivity>(renderer, mappedInput, std::move(headword),
                                                                    std::move(definition), dict.definitionsAreHtml());
    if (!activity || !activity->enableLookup(dict, std::move(lookupText))) {
      LOG_ERR("DICT", "OOM: definition activity");
      popup = Popup::Error;
      popupMsg = StrId::STR_DICT_LOW_MEMORY;
      popupTime = millis();
      requestUpdate();
      return;
    }
    startActivityForResult(std::move(activity), [this](const ActivityResult& result) {
      setResult(ActivityResult{result});
      finish();
    });
    return;
  }
  // Name the failure: a genuine miss is "Not found"; a word that WAS found but
  // couldn't be read is a real error — and we distinguish decompression from a
  // low-memory allocation from a generic read error.
  if (!ok) {
    popup = Popup::Error;
    // An index build allocates a scan buffer, so it fails the same way lookups
    // do on a fragmented heap — name that rather than a generic error.
    switch (indexResult) {
      case Dictionary::IndexResult::LowMemory:
        popupMsg = StrId::STR_DICT_LOW_MEMORY;
        break;
      case Dictionary::IndexResult::ReadError:
        popupMsg = StrId::STR_DICT_READ_FAILED;
        break;
      case Dictionary::IndexResult::Ok:
      default:
        // dict.open() failed, not the index; a missing folder gets its own message.
        popupMsg = dictMissing ? StrId::STR_DICT_NO_DICT_SET : StrId::STR_DICT_ERROR;
        break;
    }
  } else {
    switch (result) {
      case Dictionary::LookupResult::Decompress:
        popup = Popup::Error;
        popupMsg = StrId::STR_DICT_DECOMPRESS_ERROR;
        break;
      case Dictionary::LookupResult::LowMemory:
        popup = Popup::Error;
        popupMsg = StrId::STR_DICT_LOW_MEMORY;
        break;
      case Dictionary::LookupResult::ReadError:
        popup = Popup::Error;
        popupMsg = StrId::STR_DICT_READ_FAILED;
        break;
      case Dictionary::LookupResult::NotFound:
      default:
        popup = Popup::NotFound;
        popupMsg = StrId::STR_DICT_NOT_FOUND;
        break;
    }
  }
  popupTime = millis();
  requestUpdate();
}

void DictionaryWordSelectActivity::loop() {
  if (lookupPending) {
    lookupPending = false;
    performLookup();
    return;
  }
  if (popup == Popup::NotFound || popup == Popup::Error) {
    if (millis() - popupTime >= POPUP_DURATION_MS) {
      result.isCancelled = popup == Popup::Error;
      finish();
    }
  }
}

void DictionaryWordSelectActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (!page) {
    // A lookup from Dictionary search has no book page behind it: keep the
    // header (title, clock, battery) on screen under the lookup popup.
    const auto& metrics = UITheme::getInstance().getMetrics();
    GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                   tr(STR_DICTIONARY), nullptr, false);
  }

  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  if (page) page->render(renderer, fontId, marginLeft, marginTop);
  scope.endScanAndPrewarm();
  if (page) page->render(renderer, fontId, marginLeft, marginTop);

  if (popup != Popup::None) {
    GUI.drawPopup(renderer, I18N.get(popupMsg));
    return;
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
