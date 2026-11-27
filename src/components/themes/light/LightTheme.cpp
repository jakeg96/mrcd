#include "LightTheme.h"

#include <GfxRenderer.h>

#include "fontIds.h"

void LightTheme::drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                                const std::function<std::string(int index)>& buttonLabel,
                                const std::function<UIIcon(int index)>&) const {
  const auto& m = LightMetrics::values;
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  for (int i = 0; i < buttonCount; ++i) {
    const Rect row{rect.x + m.contentSidePadding, rect.y + i * (m.menuRowHeight + m.menuSpacing),
                   rect.width - m.contentSidePadding * 2, m.menuRowHeight};
    const bool selected = selectedIndex == i;
    if (selected) renderer.fillRoundedRect(row.x, row.y, row.width, row.height, m.listRowRadius, Color::Black);
    const std::string label = buttonLabel(i);
    const int textWidth = renderer.getTextWidth(UI_12_FONT_ID, label.c_str());
    renderer.drawText(UI_12_FONT_ID, row.x + (row.width - textWidth) / 2, row.y + (row.height - lineHeight) / 2,
                      label.c_str(), !selected);
  }
}
