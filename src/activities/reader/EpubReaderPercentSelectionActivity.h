#pragma once

#include <string>

#include "MappedInputManager.h"
#include "activities/Activity.h"
#include "components/UiAppHost.h"
#include "util/ButtonNavigator.h"

class EpubReaderPercentSelectionActivity final : public Activity, private UiAppHost {
 public:
  // Names the chapter at a percent, shown under the readout; may be null.
  using ChapterLookup = std::string (*)(const void* context, int percent);

  // Full-screen percent selector for jumping within a book (design "Go to %").
  explicit EpubReaderPercentSelectionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                              int initialPercent, ChapterLookup chapterLookup = nullptr,
                                              const void* chapterContext = nullptr);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  // The UiAppHost app hosts the screen: slider, step buttons and Go button.
  static void percentScreen(UiScreen& screen, void* user);
  static void onSliderEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onStepEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onOkEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildPercentScreen(UiScreen& screen);
  void cancel();
  void confirm();

  // Current percent value (0-100) shown on the slider.
  int percent = 0;
  ChapterLookup chapterLookup = nullptr;
  const void* chapterContext = nullptr;
  // Chapter name for chapterPercent, looked up again only when the percent changes.
  std::string chapterName;
  int chapterPercent = -1;

  ButtonNavigator buttonNavigator;

  // Swallow the swipe/tap fallout of a slider drag so its release can't trigger
  // the back gesture and cancel the dialog, or step the percent as a swipe.
  bool draggingSlider = false;

  // Change the current percent by a delta and wrap within bounds.
  void adjustPercent(int delta);
  // Absolute percent (clamped 0-100), from slider drag/tap positions.
  void setPercent(int value);
};
