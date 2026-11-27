#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "activities/UiListActivity.h"

// Home > Dictionary: opens the search keyboard straight away. The header's
// history button (or searching with empty text) lists recent lookups.
class DictionaryActivity final : public Activity {
 public:
  DictionaryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Dictionary", renderer, mappedInput) {}
  void onEnter() override;
  void render(RenderLock&&) override {}

 private:
  void openSearch();
  void openHistory();
  void lookUp(std::string word);
};

// Recent lookups, newest first; choosing one returns it as a KeyboardResult.
class LookupHistoryActivity final : public UiListActivity {
 public:
  LookupHistoryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

 private:
  std::vector<std::string> words_;
  std::vector<freeink::ui::ListItem> rows_;

  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;
};
