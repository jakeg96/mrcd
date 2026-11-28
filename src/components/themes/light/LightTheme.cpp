#include "LightTheme.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>

#include <algorithm>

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

Rect LightTheme::drawPopup(const GfxRenderer& renderer, const char* message) const {
  const int lh = renderer.getLineHeight(SMALL_FONT_ID);
  const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, message, EpdFontFamily::BOLD);
  const int y = BoardConfig::ACTIVE.headerOffsetY + HEADER_STATUS_TOP + (HEADER_STATUS_HEIGHT - lh) / 2;
  const int x = (renderer.getScreenWidth() - textWidth) / 2;
  // Clear only what the text covers (plus the progress line below it).
  renderer.fillRect(x - 8, y, textWidth + 16, lh + 4, false);
  renderer.drawText(SMALL_FONT_ID, x, y, message, true, EpdFontFamily::BOLD);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  return Rect{x, y, textWidth, lh};
}

void LightTheme::fillPopupProgress(const GfxRenderer& renderer, const Rect& layout, const int progress) const {
  // A thin line under the message fills left to right.
  const int fill = layout.width * std::clamp(progress, 0, 100) / 100;
  if (fill > 0) renderer.fillRect(layout.x, layout.y + layout.height + 1, fill, 2, true);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
