#include "MrcdTheme.h"

#include <BoardConfig.h>
#include <FreeInkUIGfxRenderer.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalGPIO.h>

#include <algorithm>
#include <string>

#include "fontIds.h"

namespace {
constexpr int kSubHeaderLabelGap = 8;  // between the left label and a right label
}  // namespace

void MrcdTheme::fillBatteryIcon(const GfxRenderer& renderer, Rect rect, uint16_t percentage) const {
  // The shared square outline is already drawn here; clear it and draw the
  // design glyph, the same as the header's.
  renderer.fillRect(rect.x, rect.y, rect.width + 1, rect.height, false);
  drawBatteryGlyph(renderer, rect.x, rect.y, percentage, gpio.isUsbConnected());
}

void MrcdTheme::drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label, const char* rightLabel) const {
  const int pad = MrcdMetrics::values.contentSidePadding;
  const int contentWidth = std::max(0, rect.width - pad * 2);

  int labelWidth = contentWidth;
  if (rightLabel) {
    auto truncatedRightLabel = renderer.truncatedText(SMALL_FONT_ID, rightLabel, contentWidth, EpdFontFamily::REGULAR);
    const int rightLabelWidth = renderer.getTextWidth(SMALL_FONT_ID, truncatedRightLabel.c_str());
    renderer.drawText(SMALL_FONT_ID, rect.x + rect.width - pad - rightLabelWidth, rect.y + 7,
                      truncatedRightLabel.c_str());
    labelWidth = std::max(0, contentWidth - rightLabelWidth - kSubHeaderLabelGap);
  }

  if (labelWidth > 0) {
    auto truncatedLabel = renderer.truncatedText(UI_10_FONT_ID, label, labelWidth, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, rect.x + pad, rect.y + 6, truncatedLabel.c_str(), true, EpdFontFamily::REGULAR);
  }

  renderer.drawLine(rect.x, rect.y + rect.height - 1, rect.x + rect.width - 1, rect.y + rect.height - 1, true);
}

Rect MrcdTheme::drawPopup(const GfxRenderer& renderer, const char* message) const {
  // The status row's top left, in the header clock's font, its ink centred on
  // the strip. The clock is centred, so a long message may cover it briefly;
  // it stops short of the battery on the right.
  namespace fui = freeink::ui;
  fui::GfxRendererTarget target(renderer);
  target.setFont(fui::GfxRendererTarget::FONT_LABEL, SMALL_FONT_ID);
  fui::TextStyle style;
  style.font = fui::GfxRendererTarget::FONT_LABEL;
  constexpr int kBatteryReserve = 96;  // battery glyph, its label and a gap
  const int x = headerStatusLeftX(renderer);
  const int maxWidth = std::max(0, renderer.getScreenWidth() - 2 * x - kBatteryReserve);
  const std::string text = renderer.truncatedText(SMALL_FONT_ID, message, maxWidth, EpdFontFamily::REGULAR);
  const int16_t lineH = target.lineHeight(style.font);
  const int16_t width = target.measureText(style.font, text.c_str(), style).width;
  const fui::Rect ink = target.inkBounds(style.font, text.c_str(), style);
  const int stripTop = BoardConfig::ACTIVE.headerOffsetY + HEADER_STATUS_TOP;
  const int y = stripTop + (HEADER_STATUS_HEIGHT - ink.height) / 2 - ink.y;
  // Clear only what the text covers (plus the progress line below it).
  renderer.fillRect(std::max(0, x - 8), stripTop, width + 16, HEADER_STATUS_HEIGHT + 4, false);
  target.text(fui::Rect{static_cast<int16_t>(x), static_cast<int16_t>(y), width, lineH}, text.c_str(), style);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  return Rect{x, stripTop, width, HEADER_STATUS_HEIGHT};
}

void MrcdTheme::fillPopupProgress(const GfxRenderer& renderer, const Rect& layout, const int progress) const {
  // A thin line under the message fills left to right.
  const int fill = layout.width * std::clamp(progress, 0, 100) / 100;
  if (fill > 0) renderer.fillRect(layout.x, layout.y + layout.height + 1, fill, 2, true);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
