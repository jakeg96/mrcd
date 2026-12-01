#include "DictionaryActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "activities/ActivityManager.h"
#include "activities/reader/DictionaryWordSelectActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "components/icons/history32.h"
#include "vocabulary/LookupHistory.h"

namespace fui = freeink::ui;

void DictionaryActivity::onEnter() {
  Activity::onEnter();
  openSearch();
}

void DictionaryActivity::openSearch() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_DICTIONARY), "", 64);
  if (!keyboard) {
    LOG_ERR("DICT", "OOM: search keyboard");
    onGoHome(HomeMenuItem::DICTIONARY);
    return;
  }
  keyboard->setHeaderAction(&icon_history_32);
  keyboard->setNumberRow(false);                     // words only; digits stay on the symbols layer
  keyboard->setBackButton(false);                    // Dictionary's first screen: an app opened from Home
  keyboard->setRecentWords(lookup_history::load());  // newest first; the keyboard keeps three
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      onGoHome(HomeMenuItem::DICTIONARY);
      return;
    }
    const auto& entry = std::get<KeyboardResult>(result.data);
    if (entry.headerAction) {
      openHistory();
    } else {
      lookUp(entry.text);
    }
  });
}

void DictionaryActivity::openHistory() {
  auto history = makeUniqueNoThrow<LookupHistoryActivity>(renderer, mappedInput);
  if (!history) {
    openSearch();
    return;
  }
  startActivityForResult(std::move(history), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      openSearch();
      return;
    }
    lookUp(std::get<KeyboardResult>(result.data).text);
  });
}

void DictionaryActivity::lookUp(std::string word) {
  auto lookup = makeUniqueNoThrow<DictionaryWordSelectActivity>(renderer, mappedInput, nullptr, 0, 0, std::move(word));
  if (!lookup) {
    openSearch();
    return;
  }
  lookup->setShowHistoryButton(true);
  // Back from the definition (or a "not found" popup) returns to a fresh search;
  // the result screen's history button opens the history list.
  startActivityForResult(std::move(lookup), [this](const ActivityResult& result) {
    const auto* entry = std::get_if<KeyboardResult>(&result.data);
    if (!result.isCancelled && entry && entry->headerAction) {
      openHistory();
    } else {
      openSearch();
    }
  });
}

LookupHistoryActivity::LookupHistoryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("LookupHistory", renderer, mappedInput) {}

void LookupHistoryActivity::onEnter() {
  words_ = lookup_history::load();
  rows_.resize(words_.size());
  for (size_t i = 0; i < words_.size(); ++i) {
    rows_[i].label = words_[i].c_str();
    rows_[i].actionValue = static_cast<int16_t>(i);
  }
  if (rows_.empty()) {
    rows_.resize(1);
    rows_[0].label = tr(STR_DICT_HISTORY_EMPTY);  // placeholder row; activateIndex ignores it
  }
  UiListActivity::onEnter();
}

const char* LookupHistoryActivity::headerTitle() const { return tr(STR_DICT_HISTORY); }

void LookupHistoryActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = rows_.data();
  props.count = static_cast<uint16_t>(rows_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  syncListViewport(screen, props);
  screen.list(props);
}

void LookupHistoryActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(words_.size())) return;
  app.clearTapFlash();
  setResult(KeyboardResult{words_[index]});
  finish();
}

void LookupHistoryActivity::onBackButton() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}
