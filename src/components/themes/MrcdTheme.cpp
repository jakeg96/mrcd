#include "MrcdTheme.h"

#include <BoardConfig.h>
#include <FreeInkUIGfxRenderer.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalGPIO.h>

#include <algorithm>

#include "fontIds.h"

namespace {
constexpr int kSubHeaderLabelGap = 8;  // between the left label and a right label
}  // namespace

void MrcdTheme::fillBatteryIcon(const GfxRenderer& renderer, Rect rect, uint16_t percentage) const {
  // A rounded pill with its fill meeting the outline, as in the header. The
  // shared square outline is already drawn here, so clear it first.
  const int bodyW = rect.width - 2;  // the last 2px hold the nub
  if (bodyW <= 4 || rect.height <= 4) return;
  const int radius = rect.height / 2;
  renderer.fillRect(rect.x, rect.y, rect.width + 1, rect.height, false);
  renderer.drawRoundedRect(rect.x, rect.y, bodyW, rect.height, 1, radius, true);
  renderer.fillRoundedRect(rect.x + bodyW + 1, rect.y + (rect.height - 4) / 2, 2, 4, 1, Color::Black);
  const int maxW = bodyW - 2;
  const bool charging = gpio.isUsbConnected();
  const int w = charging ? maxW : std::min(maxW, std::max(radius, static_cast<int>(percentage) * maxW / 100));
  renderer.fillRoundedRect(rect.x + 1, rect.y + 1, w, rect.height - 2, radius - 1, Color::Black);
  if (charging) drawBatteryLightningBolt(renderer, rect.x + 4, rect.y + 2);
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

void MrcdTheme::fillPopupProgress(const GfxRenderer& renderer, const Rect& layout, const int progress) const {
  // A thin line under the message fills left to right.
  const int fill = layout.width * std::clamp(progress, 0, 100) / 100;
  if (fill > 0) renderer.fillRect(layout.x, layout.y + layout.height + 1, fill, 2, true);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
