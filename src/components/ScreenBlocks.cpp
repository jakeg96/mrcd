#include "ScreenBlocks.h"

#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>

#include <algorithm>
#include <numeric>

#include "HeaderBackTapTarget.h"
#include "UITheme.h"
#include "UiAppHelpers.h"
#include "fontIds.h"
#include "icons/headerIcons.h"

namespace fui = freeink::ui;

namespace screen_blocks {

namespace {
// Text roles mapped from the designs (480x800, 1:1 pixels) to the Inter faces:
//   status, captions, body, detail labels   16px    -> Inter 16, FONT_LABEL
//   rows, buttons, values, dialog messages   20px    -> Inter 20, FONT_SMALL / FONT_BODY
//   dialog titles                            24px    -> Inter 24 SemiBold, FONT_TITLE
//   empty-state titles (medium)              24px    -> Inter 24 Medium, FONT_TITLE
//   result and problem titles                28-30px -> Inter 32 Medium
// The 32 face rides in the FONT_TITLE slot only while a block draws: the
// header has already drawn its title by then.
constexpr int16_t SIDE_MARGIN = 24;
constexpr int16_t TEXT_MAX_WIDTH = 320;
constexpr int16_t TITLE_GAP = 8;
constexpr int16_t LARGE_BODY_GAP = 16;  // body under a 32px result title
constexpr int16_t ICON_GAP = 24;        // status mark to title
constexpr int16_t DETAILS_GAP = 32;
constexpr int16_t PAIR_GAP = 18;
constexpr int16_t BUTTON_GAP = 10;
constexpr int16_t INLINE_BUTTON_GAP = 28;
constexpr int16_t INLINE_BUTTON_PAD = 24;
constexpr int16_t FOOT_BOTTOM = 40;  // foot buttons end 40px above the screen edge
constexpr int16_t WIDE_MARGIN = 32;  // bars, cards and foot buttons span the content column
constexpr int16_t PROGRESS_GAP = 32;
constexpr int16_t PROGRESS_HEIGHT = 6;
constexpr int16_t AMOUNT_GAP = 12;
constexpr int16_t NOTE_GAP = 32;
constexpr int16_t ROW_DETAILS_GAP = 40;  // above and between side-by-side pairs
constexpr int16_t ROW_PAIR_GAP = 2;      // label to value in a side-by-side pair
constexpr int16_t CARD_GAP = 40;
constexpr int16_t CARD_PADDING = 20;
constexpr int16_t CARD_LINE_GAP = 4;
constexpr uint8_t CARD_RADIUS = 16;

void bindTitleFont(fui::GfxRendererTarget& target, const Message& m) {
  target.setFont(fui::GfxRendererTarget::FONT_TITLE, m.large ? INTER_32_FONT_ID : uiScaleSpec().titleFontId);
}

void restoreTitleFont(fui::GfxRendererTarget& target) {
  target.setFont(fui::GfxRendererTarget::FONT_TITLE, uiScaleSpec().titleFontId);
}

struct MessageStyles {
  fui::TextStyle title;
  fui::TextStyle body;
  fui::TextStyle label;
  fui::TextStyle value;
};

MessageStyles messageStyles(const bool large = false, const bool semibold = false) {
  MessageStyles s;
  s.title.font = fui::GfxRendererTarget::FONT_TITLE;
  s.title.maxLines = 3;
  s.title.bold = semibold;
  s.body.font = fui::GfxRendererTarget::FONT_LABEL;
  s.body.maxLines = 6;
  s.label.font = fui::GfxRendererTarget::FONT_LABEL;
  s.value.font = fui::GfxRendererTarget::FONT_SMALL;
  s.value.maxLines = 2;
  for (fui::TextStyle* style : {&s.title, &s.body, &s.label, &s.value}) style->align = fui::TextAlign::Center;
  return s;
}

int16_t textHeight(const fui::DrawTarget& target, const char* text, const fui::TextStyle& style, const int16_t width) {
  if (!text || !*text) return 0;
  return std::max(fui::measureWrappedText(target, text, style, width).height, target.lineHeight(style.font));
}

int16_t bodyGap(const Message& m) { return m.large ? LARGE_BODY_GAP : TITLE_GAP; }

fui::TextStyle cardTitleText() {
  fui::TextStyle t;
  t.font = fui::GfxRendererTarget::FONT_SMALL;
  t.bold = true;
  t.maxLines = 2;
  return t;
}

fui::TextStyle cardBodyText() {
  fui::TextStyle t;
  t.font = fui::GfxRendererTarget::FONT_LABEL;
  t.maxLines = 2;
  return t;
}

int16_t cardHeight(const fui::DrawTarget& target, const Message& m, const int16_t wide) {
  const int16_t inner = static_cast<int16_t>(wide - 2 * CARD_PADDING);
  int h = 2 * CARD_PADDING + textHeight(target, m.cardTitle, cardTitleText(), inner);
  if (m.cardBody && *m.cardBody) h += CARD_LINE_GAP + textHeight(target, m.cardBody, cardBodyText(), inner);
  return static_cast<int16_t>(h);
}

// Height of the progress bar and amount line, with the gap above them.
int16_t progressHeight(const fui::DrawTarget& target, const Message& m, const MessageStyles& s, const int16_t width) {
  int h = 0;
  if (m.progressMax > 0) h += PROGRESS_GAP + PROGRESS_HEIGHT;
  if (m.progressText && *m.progressText)
    h += (h ? AMOUNT_GAP : PROGRESS_GAP) + textHeight(target, m.progressText, s.body, width);
  return static_cast<int16_t>(h);
}

// Height of the title, body and details, laid out in width (cards and bars
// in the wider column).
int16_t messageHeight(const fui::DrawTarget& target, const Message& m, const MessageStyles& s, const int16_t width,
                      const int16_t wide) {
  // Text first: gaps between text parts depend only on text above them, as
  // drawMessageText places them; the mark is added at the end.
  int h = textHeight(target, m.title, s.title, width);
  if (m.subtitle && *m.subtitle) h += (h ? TITLE_GAP : 0) + textHeight(target, m.subtitle, s.value, width);
  if (m.body && *m.body) h += (h ? bodyGap(m) : 0) + textHeight(target, m.body, s.body, width);
  if (m.detailsInRow && m.detailPairs) {
    h += ROW_DETAILS_GAP + target.lineHeight(s.label.font) + ROW_PAIR_GAP + target.lineHeight(s.value.font);
  } else {
    for (uint8_t i = 0; i < m.detailPairs; ++i) {
      h += (i ? PAIR_GAP : DETAILS_GAP) + textHeight(target, m.details[i * 2], s.label, width) +
           textHeight(target, m.details[i * 2 + 1], s.value, width);
    }
  }
  if (m.cardTitle) h += CARD_GAP + cardHeight(target, m, wide);
  h += progressHeight(target, m, s, width);
  if (m.note && *m.note) h += NOTE_GAP + textHeight(target, m.note, m.largeNote ? s.value : s.body, width);
  if (m.icon) h += m.icon->h + ICON_GAP;
  return static_cast<int16_t>(h);
}

// Draws the block top-down from rect's top (cards and bars span the wider
// column centred on it); returns the y below it.
int16_t drawMessageText(fui::DrawTarget& target, const fui::Rect rect, const Message& m, const MessageStyles& s,
                        const int16_t wide) {
  const int16_t wideX = static_cast<int16_t>(rect.x + (rect.width - wide) / 2);
  int16_t y = rect.y;
  if (m.icon) {
    const fui::BitmapRef icon = fui::bitmapFromIcon(*m.icon);
    target.bitmap(fui::Rect{static_cast<int16_t>(rect.x + (rect.width - icon.width) / 2), y,
                            static_cast<int16_t>(icon.width), static_cast<int16_t>(icon.height)},
                  icon, fui::BitmapMode::Center, fui::Paint::solid(fui::Color::Black));
    y = static_cast<int16_t>(y + icon.height + ICON_GAP);
  }
  const int16_t textTop = y;
  const auto put = [&](const char* text, const fui::TextStyle& style, const int16_t gapBefore) {
    if (!text || !*text) return;
    if (y != textTop) y = static_cast<int16_t>(y + gapBefore);
    const int16_t h = textHeight(target, text, style, rect.width);
    fui::drawText(target, fui::Rect{rect.x, y, rect.width, h}, text, style);
    y = static_cast<int16_t>(y + h);
  };
  put(m.title, s.title, 0);
  put(m.subtitle, s.value, TITLE_GAP);
  put(m.body, s.body, bodyGap(m));
  if (m.detailsInRow && m.detailPairs) {
    // Each pair is a column as wide as its longer line; the row is centred.
    int16_t widths[4] = {};
    const uint8_t pairs = std::min<uint8_t>(m.detailPairs, 4);
    int total = ROW_DETAILS_GAP * (pairs - 1);
    for (uint8_t i = 0; i < pairs; ++i) {
      widths[i] = std::max(target.measureText(s.label.font, m.details[i * 2], s.label).width,
                           target.measureText(s.value.font, m.details[i * 2 + 1], s.value).width);
      total += widths[i];
    }
    y = static_cast<int16_t>(y + ROW_DETAILS_GAP);
    const int16_t labelH = target.lineHeight(s.label.font);
    const int16_t valueH = target.lineHeight(s.value.font);
    int16_t x = static_cast<int16_t>(rect.x + (rect.width - total) / 2);
    for (uint8_t i = 0; i < pairs; ++i) {
      fui::drawText(target, fui::Rect{x, y, widths[i], labelH}, m.details[i * 2], s.label);
      fui::drawText(target, fui::Rect{x, static_cast<int16_t>(y + labelH + ROW_PAIR_GAP), widths[i], valueH},
                    m.details[i * 2 + 1], s.value);
      x = static_cast<int16_t>(x + widths[i] + ROW_DETAILS_GAP);
    }
    y = static_cast<int16_t>(y + labelH + ROW_PAIR_GAP + valueH);
  } else {
    for (uint8_t i = 0; i < m.detailPairs; ++i) {
      put(m.details[i * 2], s.label, i ? PAIR_GAP : DETAILS_GAP);
      put(m.details[i * 2 + 1], s.value, 0);
    }
  }
  if (m.cardTitle) {
    y = static_cast<int16_t>(y + CARD_GAP);
    const int16_t h = cardHeight(target, m, wide);
    const fui::Rect card{wideX, y, wide, h};
    target.stroke(card, fui::Paint::solid(fui::Color::Black), OUTLINE_WIDTH, CARD_RADIUS);
    const int16_t inner = static_cast<int16_t>(wide - 2 * CARD_PADDING);
    int16_t ty = static_cast<int16_t>(y + CARD_PADDING);
    const int16_t titleH = textHeight(target, m.cardTitle, cardTitleText(), inner);
    fui::drawText(target, fui::Rect{static_cast<int16_t>(wideX + CARD_PADDING), ty, inner, titleH}, m.cardTitle,
                  cardTitleText());
    if (m.cardBody && *m.cardBody) {
      ty = static_cast<int16_t>(ty + titleH + CARD_LINE_GAP);
      fui::drawText(target,
                    fui::Rect{static_cast<int16_t>(wideX + CARD_PADDING), ty, inner,
                              textHeight(target, m.cardBody, cardBodyText(), inner)},
                    m.cardBody, cardBodyText());
    }
    y = static_cast<int16_t>(y + h);
  }
  if (m.progressMax > 0) {
    y = static_cast<int16_t>(y + PROGRESS_GAP);
    const fui::Rect track{wideX, y, wide, PROGRESS_HEIGHT};
    constexpr uint8_t r = PROGRESS_HEIGHT / 2;
    target.fill(track, fui::Paint::dither(fui::Color::LightGray), r);
    const int32_t value = std::clamp<int32_t>(m.progressValue, 0, m.progressMax);
    if (value > 0) {
      const int16_t w =
          static_cast<int16_t>(std::max<int64_t>(PROGRESS_HEIGHT, static_cast<int64_t>(wide) * value / m.progressMax));
      target.fill(fui::Rect{wideX, y, w, PROGRESS_HEIGHT}, fui::Paint::solid(fui::Color::Black), r);
    }
    y = static_cast<int16_t>(y + PROGRESS_HEIGHT);
  }
  if (m.progressText && *m.progressText) {
    y = static_cast<int16_t>(y + (m.progressMax > 0 ? AMOUNT_GAP : PROGRESS_GAP));
    const int16_t h = textHeight(target, m.progressText, s.body, rect.width);
    fui::drawText(target, fui::Rect{rect.x, y, rect.width, h}, m.progressText, s.body);
    y = static_cast<int16_t>(y + h);
  }
  if (m.note && *m.note) {
    y = static_cast<int16_t>(y + NOTE_GAP);
    const fui::TextStyle& noteStyle = m.largeNote ? s.value : s.body;
    const int16_t h = textHeight(target, m.note, noteStyle, rect.width);
    fui::drawText(target, fui::Rect{rect.x, y, rect.width, h}, m.note, noteStyle);
    y = static_cast<int16_t>(y + h);
  }
  return y;
}

int16_t wideWidthFor(const fui::Rect area) { return static_cast<int16_t>(std::max(0, area.width - 2 * WIDE_MARGIN)); }

// Foot button index of count, ending FOOT_BOTTOM above the screen edge (or
// at area's foot, if that is higher).
fui::Rect footRect(const fui::Rect area, const int screenBottom, const int index, const int count) {
  const int bottom = std::min<int>(area.bottom(), screenBottom - FOOT_BOTTOM);
  const int top = bottom - count * BUTTON_HEIGHT - (count - 1) * BUTTON_GAP;
  return fui::Rect{static_cast<int16_t>(area.x + WIDE_MARGIN),
                   static_cast<int16_t>(top + index * (BUTTON_HEIGHT + BUTTON_GAP)), wideWidthFor(area), BUTTON_HEIGHT};
}

int16_t textWidthFor(const fui::Rect area) {
  return static_cast<int16_t>(std::clamp<int>(area.width - 2 * (SIDE_MARGIN + 16), 0, TEXT_MAX_WIDTH));
}

fui::TextStyle buttonText() {
  fui::TextStyle text;
  text.font = fui::GfxRendererTarget::FONT_SMALL;
  text.bold = true;
  text.align = fui::TextAlign::Center;
  return text;
}

void placeButton(UiAppHost::UiScreen& screen, const fui::Rect rect, const MessageButton& button, const bool filled) {
  fui::ButtonProps props;
  props.label = button.label;
  props.action = button.action;
  props.value = button.value;
  props.styles = buttonStyles(filled);
  props.radius = BUTTON_RADIUS;
  props.text = buttonText();
  screen.button(props, rect);
}
}  // namespace

fui::StyleSet buttonStyles(const bool filled) {
  fui::StyleSet styles = fui::defaultButtonStyles();
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint paper = fui::Paint::solid(fui::Color::White);
  fui::BoxStyle rest;
  rest.background = filled ? ink : paper;
  rest.foreground = filled ? paper : ink;
  rest.border = ink;
  rest.borderWidth = OUTLINE_WIDTH;
  rest.radius = BUTTON_RADIUS;
  // Pressed or focused: the other colour, so feedback reads on e-paper.
  fui::BoxStyle pressed = rest;
  pressed.background = filled ? paper : ink;
  pressed.foreground = filled ? ink : paper;
  styles.normal = rest;
  styles.selected = pressed;
  styles.focused = pressed;
  styles.active = pressed;
  styles.disabled = rest;
  styles.disabled.foreground = fui::Paint::dither(fui::Color::LightGray);
  return styles;
}

void styleDialog(fui::OptionDialogProps& props) {
  props.styles = fui::defaultPopupStyles();
  props.styles.normal.background = fui::Paint::solid(fui::Color::White);
  props.styles.normal.border = fui::Paint::solid(fui::Color::Black);
  props.styles.normal.borderWidth = OUTLINE_WIDTH;
  props.styles.normal.radius = DIALOG_RADIUS;
  props.styles.selected = props.styles.normal;
  props.styles.focused = props.styles.normal;
  props.styles.active = props.styles.normal;
  props.styles.disabled = props.styles.normal;
  props.padding = fui::Insets{28, SIDE_MARGIN, SIDE_MARGIN, SIDE_MARGIN};
  props.gap = 8;
  // Title 24px semibold, subject and message 20px, buttons 20px semibold.
  props.titleText.font = fui::GfxRendererTarget::FONT_TITLE;
  props.titleText.bold = true;
  props.titleText.align = fui::TextAlign::Center;
  props.titleText.maxLines = 2;
  props.headlineText.font = fui::GfxRendererTarget::FONT_SMALL;
  props.headlineText.align = fui::TextAlign::Center;
  props.headlineText.maxLines = 3;
  props.messageText = props.headlineText;
  props.messageText.maxLines = 6;
  props.buttonText = buttonText();
  props.buttonHeight = BUTTON_HEIGHT;
  props.buttonStyles = buttonStyles(false);
}

int16_t dialogWidth(const fui::Rect screen) {
  return static_cast<int16_t>(std::max<int>(0, screen.width - 2 * SIDE_MARGIN));
}

void messageScreen(UiAppHost::UiScreen& screen, const Message& message, const MessageButton primary,
                   const MessageButton secondary, const bool bottom) {
  auto& target = static_cast<fui::GfxRendererTarget&>(screen.target());
  bindTitleFont(target, message);
  const MessageStyles s = messageStyles(message.large, message.semiboldTitle);
  const fui::Rect body = screen.body();
  const int16_t width = textWidthFor(body);
  const int16_t wide = wideWidthFor(body);
  const int16_t textX = static_cast<int16_t>(body.x + (body.width - width) / 2);
  const uint8_t buttons = (primary.label ? 1 : 0) + (secondary.label ? 1 : 0);
  const int screenBottom = screen.frame().screen().bottom();

  int16_t room = body.height;
  if (bottom && buttons) room = static_cast<int16_t>(footRect(body, screenBottom, 0, buttons).y - body.y);
  const bool inlineButton = !bottom && primary.label;
  const int16_t blockH = static_cast<int16_t>(messageHeight(target, message, s, width, wide) +
                                              (inlineButton ? INLINE_BUTTON_GAP + BUTTON_HEIGHT : 0));
  // Centered in the space above the foot, lifted a little toward optical center.
  const int16_t lift = static_cast<int16_t>(std::min<int>(40, std::max(0, room - blockH) / 4));
  const int16_t top = static_cast<int16_t>(body.y + std::max(0, (room - blockH) / 2 - lift));
  const int16_t y = drawMessageText(target, fui::Rect{textX, top, width, 1}, message, s, wide);

  if (inlineButton) {
    // Sized to its label, as in the designs.
    const int16_t labelW = target.measureText(buttonText().font, primary.label, buttonText()).width;
    const int16_t w = static_cast<int16_t>(std::min<int>(body.width - 2 * SIDE_MARGIN, labelW + 2 * INLINE_BUTTON_PAD));
    placeButton(screen,
                fui::Rect{static_cast<int16_t>(body.x + (body.width - w) / 2),
                          static_cast<int16_t>(y + INLINE_BUTTON_GAP), w, BUTTON_HEIGHT},
                primary, false);
  } else if (bottom && buttons) {
    int index = 0;
    for (const MessageButton* b : {&primary, &secondary}) {
      if (!b->label) continue;
      placeButton(screen, footRect(body, screenBottom, index++, buttons), *b, b == &primary && !b->outline);
    }
  }
  restoreTitleFont(target);
}

void drawMessage(const GfxRenderer& renderer, const fui::Rect area, const Message& message, const char* footButton,
                 const bool footFilled, const char* secondFootButton) {
  fui::GfxRendererTarget target = makeUiTarget(renderer);
  bindTitleFont(target, message);
  const MessageStyles s = messageStyles(message.large, message.semiboldTitle);
  const int16_t width = textWidthFor(area);
  const int16_t wide = wideWidthFor(area);
  const int16_t blockH = messageHeight(target, message, s, width, wide);
  const int count = (footButton ? 1 : 0) + (secondFootButton ? 1 : 0);
  int16_t room = area.height;
  if (count) room = static_cast<int16_t>(footButtonRect(renderer, area, 0, count).y - area.y);
  int index = 0;
  for (const char* label : {footButton, secondFootButton}) {
    if (!label) continue;
    const bool filled = index == 0 && footFilled;
    const fui::Rect button = footButtonRect(renderer, area, index++, count);
    if (filled) {
      target.fill(button, fui::Paint::solid(fui::Color::Black), BUTTON_RADIUS);
    } else {
      target.stroke(button, fui::Paint::solid(fui::Color::Black), OUTLINE_WIDTH, BUTTON_RADIUS);
    }
    fui::TextStyle text = buttonText();
    text.inverted = filled;
    target.text(button, label, text);
  }
  const int16_t lift = static_cast<int16_t>(std::min<int>(40, std::max(0, room - blockH) / 4));
  const int16_t top = static_cast<int16_t>(area.y + std::max(0, (room - blockH) / 2 - lift));
  drawMessageText(target, fui::Rect{static_cast<int16_t>(area.x + (area.width - width) / 2), top, width, 1}, message, s,
                  wide);
}

fui::Rect footButtonRect(const GfxRenderer& renderer, const fui::Rect area, const int index, const int count) {
  return footRect(area, renderer.getScreenHeight(), index, std::max(1, count));
}

fui::Rect messageArea(const GfxRenderer& renderer) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int top = metrics.topPadding + metrics.headerHeight;
  return fui::Rect{0, static_cast<int16_t>(top), static_cast<int16_t>(renderer.getScreenWidth()),
                   static_cast<int16_t>(renderer.getScreenHeight() - top)};
}

}  // namespace screen_blocks

void catalogScreenHeader(UiAppHost::UiScreen& screen, const GfxRenderer& renderer, const char* title,
                         const fui::BitmapRef& trailingIcon, const fui::ActionId trailingAction,
                         const bool backButton) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto& theme = screen.theme();
  fui::HeaderProps header;
  header.title = title;
  header.borderEdges = fui::EdgeBottom;
  // Same battery/clock band as every GUI.drawHeader screen; the header
  // heights are unified across themes, so the buttons derive from the band.
  GUI.applyHeaderStatus(renderer, header);
  const auto frameRect = screen.frame().screen();
  const fui::Rect band = BaseTheme::headerBand(renderer,
                                               fui::Rect{frameRect.x, static_cast<int16_t>(metrics.topPadding),
                                                         frameRect.width, static_cast<int16_t>(metrics.headerHeight)},
                                               header);
  // Back button on touch boards, as on every GUI.drawHeader screen: the rect
  // goes to HeaderBackTapTarget, which MappedInputManager folds into
  // Button::Back, so each page's own Back handling applies (leaving a list,
  // cancelling a download). The action id only makes the header paint the
  // button; no screen registers it.
  if (backButton && gpio.hasTouch()) {
    static constexpr fui::ActionId PAINT_ONLY_BACK = 0xFFFF;
    header.leadingIcon = fui::bitmapFromIcon(icon_header_back_32);
    header.leadingAction = PAINT_ONLY_BACK;
    // Every state identical, like the trailing icon: no filled active box,
    // and a tap flash (never cleared, since no handler owns this action)
    // renders the same as the resting state instead of sticking.
    header.leadingStyles = fui::plainStyles(fui::Paint::solid(fui::Color::Black));
    HeaderBackTapTarget::set(band.x + 4, band.y + 4 + header.actionOffsetY, header.leadingSize, header.leadingSize);
  }
  if (trailingIcon && trailingAction != fui::NO_ACTION) {
    header.trailingIcon = trailingIcon;
    header.trailingAction = trailingAction;
  }
  header.titleText = theme.titleText;
  header.titleText.align = theme.headerTitleAlign;
  header.styles = theme.popup;
  if (header.styles.normal.border.kind == fui::PaintKind::None && theme.headerUnderline > 0) {
    header.styles.normal.border = fui::Paint::solid(fui::Color::Black);
    header.styles.normal.borderWidth = theme.headerUnderline;
  }
  header.trailingStyles = fui::plainStyles(fui::Paint::solid(fui::Color::Black));
  header.sidePadding = theme.headerSidePadding;
  header.minTouchSize = theme.minTouchSize;
  fui::header(screen.frame(), band, header);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing), 0,
                  static_cast<int16_t>(metrics.buttonHintsHeight), 0});
}

void catalogCenteredBlock(UiAppHost::UiScreen& screen, const std::initializer_list<CatalogLine> lines) {
  const int count = static_cast<int>(lines.size());
  if (count == 0) return;
  // Long lines (sign-in hints, server errors) wrap instead of clipping.
  fui::TextStyle centered = screen.theme().bodyText;
  centered.align = fui::TextAlign::Center;
  centered.maxLines = 4;
  const int16_t gap = screen.theme().spaceMd;
  const int16_t pad = static_cast<int16_t>(UITheme::getInstance().getMetrics().contentSidePadding);
  const int16_t width = static_cast<int16_t>(screen.body().width - 2 * pad);
  const auto styleOf = [&](const CatalogLine& line) {
    fui::TextStyle style = centered;
    style.bold = line.bold;
    return style;
  };
  const auto heightOf = [&](const CatalogLine& line) {
    const int16_t h = fui::measureWrappedText(screen.target(), line.text ? line.text : "", styleOf(line), width).height;
    return std::max(h, screen.target().lineHeight(centered.font));
  };
  const int blockH = std::accumulate(lines.begin(), lines.end(), gap * (count - 1),
                                     [&](const int sum, const CatalogLine& line) { return sum + heightOf(line); });
  const fui::Rect body = screen.body();
  if (body.height > blockH) screen.spacer(static_cast<int16_t>((body.height - blockH) / 2));
  int i = 0;
  for (const CatalogLine& line : lines) {
    const fui::Rect rect = screen.takeTop(heightOf(line), ++i < count ? gap : 0).inset(fui::Insets{0, pad, 0, pad});
    screen.target().text(rect, line.text ? line.text : "", styleOf(line));
  }
}

void catalogDownloadScreen(UiAppHost::UiScreen& screen, const char* status, const size_t progress, const size_t total,
                           const fui::ActionId cancelAction) {
  // Design "OpdsDownloading": title, the item, a thin bar and the amount, with
  // Cancel at the foot. Without a total there is no bar, only the count.
  char amount[40];
  const auto mb = [](char* out, const size_t size, const size_t bytes) {
    const unsigned tenths = static_cast<unsigned>((static_cast<unsigned long long>(bytes) * 10 + (1 << 19)) >> 20);
    snprintf(out, size, "%u.%u", tenths / 10, tenths % 10);
  };
  char done[12];
  mb(done, sizeof(done), progress);
  screen_blocks::Message message;
  message.title = tr(STR_DOWNLOADING);
  message.semiboldTitle = true;
  message.body = status;
  if (total > 0) {
    char all[12];
    mb(all, sizeof(all), total);
    snprintf(amount, sizeof(amount), tr(STR_AMOUNT_OF_MB), done, all);
    message.progressValue = static_cast<int32_t>(static_cast<unsigned long long>(progress) * 1000 / total);
    message.progressMax = 1000;
  } else {
    snprintf(amount, sizeof(amount), "%s MB", done);
  }
  message.progressText = amount;
  screen_blocks::MessageButton cancel;
  if (cancelAction != fui::NO_ACTION) {
    cancel.label = tr(STR_CANCEL);
    cancel.action = cancelAction;
    cancel.outline = true;
  }
  screen_blocks::messageScreen(screen, message, cancel, {}, true);
}
