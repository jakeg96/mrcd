#pragma once
#include <Icon.h>

#include <initializer_list>

#include "UiAppHost.h"

class GfxRenderer;

// Shared FreeInkUI building blocks, so screens reuse one drawing path instead
// of each laying out its own messages, dialogs and buttons: the dialog and
// button styles, the message screen (empty states, results, problems), and
// the catalog screens (header band, centered lines, download progress).

namespace screen_blocks {

constexpr int16_t BUTTON_HEIGHT = 52;
constexpr uint8_t BUTTON_RADIUS = 12;
constexpr uint8_t DIALOG_RADIUS = 20;
constexpr uint8_t OUTLINE_WIDTH = 2;

// Rounded 2px outline button; filled marks the primary action (black, white
// text), the rest stay white.
freeink::ui::StyleSet buttonStyles(bool filled);

// Panel, text and button styles for a centered dialog. Buttons are full-size
// outline buttons; the caller marks a primary one with buttonStyles(true).
void styleDialog(freeink::ui::OptionDialogProps& props);

// Dialog width: the screen less the side margins.
int16_t dialogWidth(freeink::ui::Rect screen);

// Text of a message screen: a title, a wrapped body, and optional
// label/value detail pairs ({label0, value0, label1, value1, ...}).
struct Message {
  // Optional 56px mark above the title (components/icons/statusIcons56.h).
  const freeink::Icon* icon = nullptr;
  const char* title = nullptr;
  const char* subtitle = nullptr;  // 20px line under the title (a network name)
  const char* body = nullptr;
  const char* const* details = nullptr;
  uint8_t detailPairs = 0;
  // Pairs side by side, centred (Current / New version), instead of stacked.
  bool detailsInRow = false;
  // Progress under the text (downloads, updates): a 6px bar when
  // progressMax > 0, then a 16px amount line ("31 of 65 MB").
  int32_t progressValue = 0;
  int32_t progressMax = 0;
  const char* progressText = nullptr;
  // Outlined card under the text (the item on offer): a 20px semibold name
  // over a 16px detail line, left-aligned.
  const char* cardTitle = nullptr;
  const char* cardBody = nullptr;
  // 16px note under everything else ("Keep the reader charging").
  const char* note = nullptr;
  bool largeNote = false;  // the note at 20px (About's web address)
  // Semibold 24px title (download and transfer screens); empty states keep
  // the medium weight.
  bool semiboldTitle = false;
  // Large semibold title for results and problems (Crash, USB drive); empty
  // states keep the smaller medium title.
  bool large = false;
};

struct MessageButton {
  const char* label = nullptr;
  freeink::ui::ActionId action = freeink::ui::NO_ACTION;
  int16_t value = 0;     // event value, so two buttons can share one action
  bool outline = false;  // a bottom primary drawn as an outline (Cancel on a download)
};

// Message centered in the screen body. One button sits under the text as an
// outline button (empty states); with bottom = true the buttons span the
// width at the foot of the screen, the primary one filled (results, errors).
void messageScreen(UiAppHost::UiScreen& screen, const Message& message, MessageButton primary = {},
                   MessageButton secondary = {}, bool bottom = false);

// Draw-only message for screens not hosted by FreeInkUI: centered in area,
// with up to two full-width buttons at its foot (the screen handles the tap,
// see footButtonRect). The first is filled unless footFilled is false.
void drawMessage(const GfxRenderer& renderer, freeink::ui::Rect area, const Message& message,
                 const char* footButton = nullptr, bool footFilled = true, const char* secondFootButton = nullptr);

// Foot button index (0 = top) of count, as drawMessage and messageScreen
// place them in area.
freeink::ui::Rect footButtonRect(const GfxRenderer& renderer, freeink::ui::Rect area, int index, int count);

// The area under the header band down to the screen foot, for drawMessage.
freeink::ui::Rect messageArea(const GfxRenderer& renderer);

}  // namespace screen_blocks

// Draw the unified themed header (status band, title, rule, and a back button
// on touch boards) and reserve the button-hint band below the content. A
// trailing icon (e.g. search) becomes a header button.
void catalogScreenHeader(UiAppHost::UiScreen& screen, const GfxRenderer& renderer, const char* title,
                         const freeink::ui::BitmapRef& trailingIcon = {},
                         freeink::ui::ActionId trailingAction = freeink::ui::NO_ACTION, bool backButton = true);

// One line of a centered message block; bold marks a heading line.
struct CatalogLine {
  const char* text;
  bool bold = false;
};

// Vertically centered stack of short lines in the remaining content band
// (error screens, completion notices, sign-in hints).
void catalogCenteredBlock(UiAppHost::UiScreen& screen, std::initializer_list<CatalogLine> lines);

// Centered download screen: heading, item title, download progress and, when
// cancelAction is a real action, a Cancel button. A progress bar is shown when
// the total is known (total > 0), otherwise a running byte count.
void catalogDownloadScreen(UiAppHost::UiScreen& screen, const char* status, size_t progress, size_t total,
                           freeink::ui::ActionId cancelAction = freeink::ui::NO_ACTION);
