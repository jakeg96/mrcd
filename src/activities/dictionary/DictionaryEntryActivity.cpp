#include "DictionaryEntryActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "activities/ActivityResult.h"
#include "activities/reader/DictionaryWordSelectActivity.h"
#include "components/SdkIcon.h"
#include "components/UITheme.h"
#include "components/icons/history32.h"
#include "fontIds.h"
#include "util/Dictionary.h"

namespace {
constexpr int kSide = 28;         // left margin of the text column
constexpr int kNumberWidth = 24;  // sense number column
constexpr int kRightMargin = 36;  // clear of the scroll bar
// Definitions and examples are set in the UI font, sized to follow the reader
// font size: reader point sizes are at 150 DPI (12pt is about 25px, 18pt about
// 37px), so 12-14pt use Inter 24 and 16pt and up use Inter 32. Examples are set
// off with an indent and quote marks instead of italics.
constexpr int kBodyLeading = 4;
int bodyFont() { return SETTINGS.fontPointSize >= 16 ? INTER_32_FONT_ID : UI_12_FONT_ID; }
constexpr int kExampleIndent = 14;  // examples sit in from the definition

bool isAscii(const std::string& s) {
  return std::all_of(s.begin(), s.end(), [](const char c) { return static_cast<unsigned char>(c) < 0x80; });
}

int viewportTop() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return metrics.topPadding + metrics.headerHeight + 8;
}
}  // namespace

int DictionaryEntryActivity::fontFor(const Style style) const {
  switch (style) {
    case Style::Headword:
      return isAscii(headword) ? DICT_HEADWORD_FONT_ID : INTER_32_FONT_ID;
    case Style::Pronunciation:
      return DICT_IPA_FONT_ID;  // the UI fonts have no IPA symbols
    case Style::Label:
      return SMALL_FONT_ID;
    default:
      return bodyFont();
  }
}

void DictionaryEntryActivity::layout() {
  lines.clear();
  const Rect content = UITheme::getContentArea(renderer);
  const int left = content.x + kSide;
  const int textX = left + std::max(kNumberWidth, renderer.getTextWidth(bodyFont(), "10", EpdFontFamily::BOLD) + 8);
  const int textWidth = content.x + content.width - kRightMargin - textX;
  const int bodyFontId = bodyFont();
  const int bodyLh = renderer.getLineHeight(bodyFontId) + kBodyLeading;

  int y = 0;
  lines.push_back(Line{y, static_cast<int16_t>(left), Style::Headword, headword});
  y += renderer.getLineHeight(fontFor(Style::Headword));
  if (!entry.pronunciation.empty()) {
    lines.push_back(Line{y, static_cast<int16_t>(left), Style::Pronunciation, entry.pronunciation});
    y += renderer.getLineHeight(DICT_IPA_FONT_ID);
  }
  y += 18;

  for (const auto& section : entry.sections) {
    std::string label = section.partOfSpeech;
    std::transform(label.begin(), label.end(), label.begin(),
                   [](const unsigned char c) { return static_cast<char>(toupper(c)); });
    lines.push_back(Line{y, static_cast<int16_t>(left), Style::Label, label});
    y += renderer.getLineHeight(SMALL_FONT_ID) + 10;

    int number = 1;
    for (const auto& sense : section.senses) {
      char numberText[4];
      snprintf(numberText, sizeof(numberText), "%d", number++);
      lines.push_back(Line{y, static_cast<int16_t>(left), Style::Number, numberText});
      for (const auto& part : renderer.wrappedText(bodyFontId, sense.text.c_str(), textWidth, 6)) {
        lines.push_back(Line{y, static_cast<int16_t>(textX), Style::Body, part});
        y += bodyLh;
      }
      if (!sense.example.empty()) {
        y += 2;
        const std::string quoted = "\xE2\x80\x9C" + sense.example + "\xE2\x80\x9D";
        for (const auto& part : renderer.wrappedText(bodyFontId, quoted.c_str(), textWidth - kExampleIndent, 4)) {
          lines.push_back(Line{y, static_cast<int16_t>(textX + kExampleIndent), Style::Example, part});
          y += bodyLh;
        }
      }
      y += 12;
    }
    y += 14;
  }

  // Page breaks fall between lines; a page never starts part-way through one.
  pageStarts.assign(1, 0);
  const int viewportH = renderer.getScreenHeight() - viewportTop() - 16;
  for (const auto& line : lines) {
    const int bottom = line.y + renderer.getLineHeight(fontFor(line.style));
    if (bottom - pageStarts.back() > viewportH && line.y > pageStarts.back()) pageStarts.push_back(line.y);
  }
  page = 0;
}

void DictionaryEntryActivity::onEnter() {
  Activity::onEnter();
  layout();
  requestUpdate();
}

void DictionaryEntryActivity::turnPage(const int delta) {
  const int next = std::clamp(page + delta, 0, static_cast<int>(pageStarts.size()) - 1);
  if (next == page) return;
  page = next;
  requestUpdate();
}

void DictionaryEntryActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  buttonNavigator.onNext([this] { turnPage(1); });
  buttonNavigator.onPrevious([this] { turnPage(-1); });

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) {
    turnPage(1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down) {
    turnPage(-1);
    return;
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return;
  if (showHistory && x >= historyX - 8 && x < historyX + 40 && y >= historyY - 8 && y < historyY + 40) {
    haptic_feedback::touchAction();
    setResult(KeyboardResult{"", true});
    finish();
    return;
  }
  const std::string word = wordAt(x, y);
  if (!word.empty()) {
    haptic_feedback::touchAction();
    lookUp(word);
  }
}

// The word under a tap on a definition or example line, without punctuation.
std::string DictionaryEntryActivity::wordAt(const int x, const int y) const {
  const int top = viewportTop();
  const int start = pageStarts[page];
  for (const auto& line : lines) {
    if (line.style != Style::Body && line.style != Style::Example) continue;
    const int lineY = top + line.y - start;
    const int font = fontFor(line.style);
    if (y < lineY || y >= lineY + renderer.getLineHeight(font) || x < line.x) continue;
    constexpr auto style = EpdFontFamily::REGULAR;
    size_t wordStart = 0;
    while (wordStart < line.text.size()) {
      size_t wordEnd = line.text.find(' ', wordStart);
      if (wordEnd == std::string::npos) wordEnd = line.text.size();
      const int right = line.x + renderer.getTextWidth(font, line.text.substr(0, wordEnd).c_str(), style);
      if (x < right) return Dictionary::cleanWord(line.text.substr(wordStart, wordEnd - wordStart).c_str());
      wordStart = wordEnd + 1;
    }
  }
  return {};
}

void DictionaryEntryActivity::lookUp(const std::string& word) {
  auto lookup = makeUniqueNoThrow<DictionaryWordSelectActivity>(renderer, mappedInput, nullptr, 0, 0, word);
  if (!lookup) return;
  lookup->setShowHistoryButton(showHistory);
  startActivityForResult(std::move(lookup), [this](const ActivityResult& result) {
    // The history button on a nested definition closes the whole stack.
    const auto* entry = std::get_if<KeyboardResult>(&result.data);
    if (!result.isCancelled && entry && entry->headerAction) {
      setResult(ActivityResult{result});
      finish();
      return;
    }
    requestUpdate();
  });
}

void DictionaryEntryActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect content = UITheme::getContentArea(renderer);
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_DICTIONARY));
  if (showHistory) {
    const Rect icon = BaseTheme::headerTrailingIcon(renderer, 32);
    historyX = icon.x;
    historyY = icon.y;
    drawSdkIcon(renderer, icon_history_32, historyX, historyY);
  }

  const int top = viewportTop();
  const int bottom = renderer.getScreenHeight() - 16;
  const int start = pageStarts[page];
  const int end = page + 1 < static_cast<int>(pageStarts.size()) ? pageStarts[page + 1] : INT32_MAX;
  const auto drawLines = [&] {
    for (const auto& line : lines) {
      if (line.y < start || line.y >= end) continue;
      const int y = top + line.y - start;
      const int font = fontFor(line.style);
      const auto style = line.style == Style::Headword || line.style == Style::Label || line.style == Style::Number
                             ? EpdFontFamily::BOLD
                             : EpdFontFamily::REGULAR;
      renderer.drawText(font, line.x, y, line.text.c_str(), true, style);
    }
  };
  // Two passes inside a prewarm scope, as on the reader's definition screen:
  // the compressed fonts (Inter 32, headword) unpack each glyph group once per
  // page instead of on demand for every character.
  if (auto* fcm = renderer.getFontCacheManager()) {
    auto scope = fcm->createPrewarmScope();
    drawLines();  // scan pass: records codepoints only
    scope.endScanAndPrewarm();
    drawLines();
  } else {
    drawLines();
  }

  // Scroll track with a thumb for the current page, matching the lists.
  const int pages = static_cast<int>(pageStarts.size());
  if (pages > 1) {
    const int x = content.x + content.width - 12 - 4;
    const int h = bottom - top;
    const int thumbH = std::max(24, h / pages);
    const int thumbY = top + (h - thumbH) * page / (pages - 1);
    renderer.fillRect(x + 1, top, 2, h, true);
    renderer.fillRect(x, thumbY, 4, thumbH, true);
  }

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
