#pragma once

#include "components/themes/lyra/Lyra3CoversTheme.h"

// Minimal monochrome look: large centered text, solid black rounded
// selection, centered headers and no button hints.
namespace LightMetrics {
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = Lyra3CoversMetrics::values;
  v.headerUnderlineSize = 0;
  v.headerTitleAlign = 1;  // center
  v.listRowRadius = 10;
  v.listTitleBold = true;
  v.listScrollWidth = 3;
  v.listSelectionStyle = 0;  // invert fill
  v.listRowHeight = 44;
  v.listWithSubtitleRowHeight = 64;
  v.menuRowHeight = 52;
  v.menuSpacing = 0;
  v.popupFrameThickness = 1;
  v.popupCornerRadius = 0;
  v.controlRadius = 0;
  v.sheetRadius = 0;
  v.capsuleRadius = 0;
  return v;
}();
}  // namespace LightMetrics

class LightTheme : public Lyra3CoversTheme {
 public:
  void drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                      const std::function<std::string(int index)>& buttonLabel,
                      const std::function<UIIcon(int index)>& rowIcon) const override;
  void drawButtonHints(GfxRenderer&, const char*, const char*, const char*, const char*) const override {}
  void drawSideButtonHints(const GfxRenderer&, const char*, const char*) const override {}
  bool showsFileIcons() const override { return false; }
  // Popups are plain text centered in the header's status row, no box.
  Rect drawPopup(const GfxRenderer& renderer, const char* message) const override;
  void fillPopupProgress(const GfxRenderer& renderer, const Rect& layout, int progress) const override;
};
