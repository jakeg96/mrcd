#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"
#include "util/WiktionaryEntry.h"

// Light-theme definition screen: large headword, pronunciation, and numbered
// senses under each part of speech. Pages turn with swipes or Next/Previous.
// Tapping a word in a definition or example looks it up. When the history
// button is shown, tapping it finishes with
// KeyboardResult::headerAction set.
class DictionaryEntryActivity final : public Activity {
 public:
  DictionaryEntryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string headword,
                          wiktionary::Entry entry, bool showHistory)
      : Activity("DictionaryEntry", renderer, mappedInput),
        headword(std::move(headword)),
        entry(std::move(entry)),
        showHistory(showHistory) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Style : uint8_t { Headword, Pronunciation, Label, Number, Body, Example };
  struct Line {
    int y = 0;  // from the top of the content
    int16_t x = 0;
    Style style = Style::Body;
    std::string text;
  };

  void layout();
  void turnPage(int delta);
  int fontFor(Style style) const;
  std::string wordAt(int x, int y) const;
  void lookUp(const std::string& word);

  std::string headword;
  wiktionary::Entry entry;
  const bool showHistory;
  ButtonNavigator buttonNavigator;
  std::vector<Line> lines;
  std::vector<int> pageStarts;  // content y at the top of each page
  int page = 0;
  int historyX = 0;
  int historyY = 0;
};
