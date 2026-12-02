#pragma once
#include "activities/UiListActivity.h"

// Design "SetAbout": the MRCD wordmark, version, device, origin and licence,
// with a Device details button that opens the hardware list support asks for.
class AboutActivity final : public UiListActivity {
 public:
  explicit AboutActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

 private:
  int listCount() const override { return 1; }  // the Device details button
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
};
