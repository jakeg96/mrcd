#pragma once

#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Grid of the last six books read: cover, title and progress. Tapping (or
// Confirm) opens a book; Back returns Home.
class RecentBooksActivity final : public Activity {
 public:
  RecentBooksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("RecentBooks", renderer, mappedInput) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int kMaxBooks = 6;
  static constexpr int kColumns = 3;

  struct Cell {
    int x, y, w, coverH;
  };
  Cell cellFor(int index) const;
  int coverHeight() const;
  int indexAt(int x, int y) const;

  ButtonNavigator buttonNavigator;
  std::vector<RecentBook> books;
  std::vector<int> progress;  // percent read, -1 when unknown
  int selected = 0;
  bool thumbsChecked = false;
};
