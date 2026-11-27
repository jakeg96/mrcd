#pragma once

#include "components/themes/lyra/Lyra3CoversTheme.h"

// Minimal monochrome look: text-only menus, square corners, solid black
// selection, thin rules. Builds on Lyra Extended's three-cover home.
namespace LightMetrics {
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = Lyra3CoversMetrics::values;
  v.headerUnderlineSize = 1;
  v.listRowRadius = 0;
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
  bool showsFileIcons() const override { return false; }
};
