#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"

class MappedInputManager;

// Full-screen single choice (design "Settings — choice picker"): the setting
// name as the header, one 56px row per option, the current one SemiBold with
// a check. Tapping a row returns ChoiceResult; Back cancels.
class ChoiceListActivity final : public UiListActivity {
 public:
  ChoiceListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string title,
                     std::vector<std::string> options, int currentIndex);

  void onEnter() override;

 private:
  int listCount() const override { return static_cast<int>(options.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override { return title.c_str(); }

  std::string title;
  std::vector<std::string> options;
  std::vector<freeink::ui::ListItem> rows;
  int currentIndex;
  freeink::ui::BitmapRef check{};
};
