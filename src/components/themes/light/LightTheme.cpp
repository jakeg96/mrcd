#include "LightTheme.h"

#include <BoardConfig.h>
#include <FreeInkUIGfxRenderer.h>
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
  // Same font and placement as the header clock: its ink centers on the status strip.
  namespace fui = freeink::ui;
  fui::GfxRendererTarget target(renderer);
  target.setFont(fui::GfxRendererTarget::FONT_LABEL, SMALL_FONT_ID);
  fui::TextStyle style;
  style.font = fui::GfxRendererTarget::FONT_LABEL;
  const int16_t lineH = target.lineHeight(style.font);
  const int16_t width = target.measureText(style.font, message, style).width;
  const fui::Rect ink = target.inkBounds(style.font, message, style);
  const int stripTop = BoardConfig::ACTIVE.headerOffsetY + HEADER_STATUS_TOP;
  const int y = stripTop + (HEADER_STATUS_HEIGHT - ink.height) / 2 - ink.y;
  const int x = (renderer.getScreenWidth() - width) / 2;
  // Clear only what the text covers (plus the progress line below it).
  renderer.fillRect(x - 8, stripTop, width + 16, HEADER_STATUS_HEIGHT + 4, false);
  target.text(fui::Rect{static_cast<int16_t>(x), static_cast<int16_t>(y), width, lineH}, message, style);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  return Rect{x, stripTop, width, HEADER_STATUS_HEIGHT};
}

void LightTheme::fillPopupProgress(const GfxRenderer& renderer, const Rect& layout, const int progress) const {
  // A thin line under the message fills left to right.
  const int fill = layout.width * std::clamp(progress, 0, 100) / 100;
  if (fill > 0) renderer.fillRect(layout.x, layout.y + layout.height + 1, fill, 2, true);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
