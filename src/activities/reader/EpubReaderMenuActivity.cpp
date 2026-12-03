#include "EpubReaderMenuActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <I18n.h>

#include <algorithm>
#include <utility>

#include "CrossPointSettings.h"
#include "KOReaderCredentialStore.h"
#include "MappedInputManager.h"
#include "ReaderUtils.h"
#include "components/ScreenBlocks.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/icons/chevronRight32.h"
#include "components/icons/listIcons.h"
#include "util/SlideSwitch.h"

namespace fui = freeink::ui;

EpubReaderMenuActivity::EpubReaderMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                               const std::string& title, const int currentPage, const int totalPages,
                                               const int bookProgressPercent, const uint8_t currentOrientation,
                                               const bool hasFootnotes, const bool hasBookmarks,
                                               const bool hasClippings, MenuAction& selectedAction,
                                               std::string chapterTitle)
    : UiListActivity("EpubReaderMenu", renderer, mappedInput),
      selectedAction(selectedAction),
      title(title),
      chapterTitle(std::move(chapterTitle)),
      pendingOrientation(currentOrientation),
      currentPage(currentPage),
      totalPages(totalPages),
      bookProgressPercent(bookProgressPercent) {
  buildMenuItems(menuItems, hasFootnotes, hasBookmarks, hasClippings);
  chevron = fui::bitmapFromIcon(icon_chevron_right_32);
}

void EpubReaderMenuActivity::onEnter() {
  RenderLock lock;
  UiListActivity::onEnter();
  app.on(ACTION_HOME, &EpubReaderMenuActivity::onHomeAction, this);
  app.on(ACTION_BOOKMARK, &EpubReaderMenuActivity::onBookmarkAction, this);
  // Reopen on the page and row last used (a child screen cancelled back here).
  showMore = onMorePage(selectedAction);
  buildMenuRowItems();
  int row = 0;
  for (int i = 0; i < pageCount; ++i) {
    if (pageRows[i] != MORE_ROW && menuItems[pageRows[i]].action == selectedAction) row = i;
  }
  nav.reset(row);
}

bool EpubReaderMenuActivity::onMainPage(const MenuAction action) {
  switch (action) {
    case MenuAction::SELECT_CHAPTER:
    case MenuAction::BOOKMARKS:
    case MenuAction::GO_TO_PERCENT:
    case MenuAction::VIEW_CLIPPINGS:
    case MenuAction::TEXT_SETTINGS:
      return true;
    default:
      return false;
  }
}

bool EpubReaderMenuActivity::onMorePage(const MenuAction action) {
  return !onMainPage(action) && action != MenuAction::GO_HOME && action != MenuAction::TOGGLE_BOOKMARK;
}

void EpubReaderMenuActivity::showPage(const bool more, const int selectRow) {
  showMore = more;
  buildMenuRowItems();
  nav.reset(std::clamp(selectRow, 0, std::max(0, pageCount - 1)));
  requestUpdate();
}

void EpubReaderMenuActivity::finishWith(const MenuAction action) {
  app.clearTapFlash();
  setResult(MenuResult{static_cast<int>(action), pendingOrientation, selectedPageTurnOption});
  finish();
}

void EpubReaderMenuActivity::onHomeAction(const fui::ActionEvent&, void* user) {
  static_cast<EpubReaderMenuActivity*>(user)->finishWith(MenuAction::GO_HOME);
}

void EpubReaderMenuActivity::onBookmarkAction(const fui::ActionEvent&, void* user) {
  static_cast<EpubReaderMenuActivity*>(user)->finishWith(MenuAction::TOGGLE_BOOKMARK);
}

void EpubReaderMenuActivity::onExit() {
  if (nav.selected >= 0 && nav.selected < pageCount && pageRows[nav.selected] != MORE_ROW) {
    selectedAction = menuItems[pageRows[nav.selected]].action;
  }
  UiListActivity::onExit();
}

// Fills pageRows and menuRowItems for the current page. Runs when the page
// changes; buildScreen() only touches the rows with a live value.
void EpubReaderMenuActivity::buildMenuRowItems() {
  pageCount = 0;
  for (size_t i = 0; i < menuItems.size() && pageCount < static_cast<int>(MAX_MENU_ITEMS); i++) {
    if (showMore ? onMorePage(menuItems[i].action) : onMainPage(menuItems[i].action)) {
      pageRows[pageCount++] = static_cast<int>(i);
    }
  }
  if (!showMore) pageRows[pageCount++] = MORE_ROW;
  for (int row = 0; row < pageCount; ++row) {
    fui::ListItem item;
    item.label = pageRows[row] == MORE_ROW ? tr(STR_TOOL_MORE) : I18N.get(menuItems[pageRows[row]].labelId);
    item.actionValue = static_cast<int16_t>(row);
    if (!showMore) item.valueIcon = &chevron;
    menuRowItems[row] = item;
  }
}

void EpubReaderMenuActivity::buildMenuItems(std::vector<MenuItem>& items, const bool hasFootnotes,
                                            const bool hasBookmarks, const bool hasClippings) {
  items.clear();
  items.reserve(MAX_MENU_ITEMS);
  items.push_back({MenuAction::SELECT_CHAPTER, StrId::STR_SELECT_CHAPTER});
  if (hasFootnotes) {
    items.push_back({MenuAction::FOOTNOTES, StrId::STR_FOOTNOTES});
  }
  if (hasBookmarks) {
    items.push_back({MenuAction::BOOKMARKS, StrId::STR_BOOKMARKS});
  }
  items.push_back({MenuAction::TOGGLE_BOOKMARK, StrId::STR_TOGGLE_BOOKMARK});
  items.push_back({MenuAction::SAVE_CLIPPING, StrId::STR_SAVE_CLIPPING});
  if (hasClippings) {
    items.push_back({MenuAction::VIEW_CLIPPINGS, StrId::STR_VIEW_CLIPPINGS});
  }
  if (!slideSwitchOwns(CrossPointSettings::SLIDE_SWITCH_NIGHT_MODE)) {
    items.push_back({MenuAction::NIGHT_MODE, StrId::STR_NIGHT_MODE});
  }
  if (Frontlight.present() && !slideSwitchOwnsLight()) {
    items.push_back({MenuAction::FRONTLIGHT, StrId::STR_FRONTLIGHT});
  }
  if (bleturner::status().compiledIn && SETTINGS.ble.peerAddr[0] != '\0') {
    items.push_back({MenuAction::BLUETOOTH, StrId::STR_BT_PAGE_TURNER});
  }
  if (SETTINGS.dictionaryName[0] != '\0') {
    items.push_back({MenuAction::DICTIONARY, StrId::STR_LOOKUP});
  }
  items.push_back({MenuAction::ROTATE_SCREEN, StrId::STR_ORIENTATION});
  items.push_back({MenuAction::AUTO_PAGE_TURN, StrId::STR_AUTO_TURN_PAGES_PER_MIN});
  items.push_back({MenuAction::GO_TO_PERCENT, StrId::STR_GO_TO_PERCENT});
  items.push_back({MenuAction::SCREENSHOT, StrId::STR_SCREENSHOT_BUTTON});
  items.push_back({MenuAction::DISPLAY_QR, StrId::STR_DISPLAY_QR});
  items.push_back({MenuAction::GO_HOME, StrId::STR_GO_HOME_BUTTON});
  if (KOREADER_STORE.hasCredentials()) {
    items.push_back({MenuAction::SYNC, StrId::STR_SYNC_PROGRESS});
  }
  items.push_back({MenuAction::DELETE_CACHE, StrId::STR_DELETE_CACHE});
  items.push_back({MenuAction::TEXT_SETTINGS, StrId::STR_TEXT_SETTINGS});
}

void EpubReaderMenuActivity::toggleBluetooth() {
  SETTINGS.ble.enabled = SETTINGS.ble.enabled ? 0 : 1;
  if (!SETTINGS.ble.enabled) bleturner::switchOff();
  SETTINGS.saveToFile();
  // Enabling waits for the main-loop lifecycle's reader heap gates, then says in the status bar
  // whether a remote linked.
  if (SETTINGS.ble.enabled) bleturner::requestConnect();
}

void EpubReaderMenuActivity::closeCancelled() {
  ActivityResult result;
  result.isCancelled = true;
  result.data = MenuResult{-1, pendingOrientation, selectedPageTurnOption};
  setResult(std::move(result));
  finish();
}

bool EpubReaderMenuActivity::handleHomeGesture() {
  closeCancelled();
  return true;
}

void EpubReaderMenuActivity::activateIndex(const int index) {
  if (optionPopup.isActive()) return;
  // The activated row leaves this screen (popup or finish); a lingering flash
  // would gray an unrelated element on the next render.
  app.clearTapFlash();
  nav.selected = index;
  if (index < 0 || index >= pageCount) return;
  if (pageRows[index] == MORE_ROW) {
    showPage(true, 0);
    return;
  }

  const auto selectedAction = menuItems[pageRows[index]].action;
  if (selectedAction == MenuAction::ROTATE_SCREEN) {
    optionPopup.show(StrId::STR_ORIENTATION, orientationLabels.data(), static_cast<int>(orientationLabels.size()),
                     pendingOrientation, [this](int idx) {
                       pendingOrientation = idx;
                       // Rotate the menu immediately. Only the renderer turns;
                       // SETTINGS.orientation stays unchanged so the reader's
                       // result handler still detects the change and reflows.
                       ReaderUtils::applyOrientation(renderer, pendingOrientation);
                       app.setDevice(uiTarget.deviceContext());  // hit rects follow the new frame
                       requestUpdate(true);
                     });
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::AUTO_PAGE_TURN) {
    optionPopup.show(I18N.get(StrId::STR_AUTO_TURN_PAGES_PER_MIN), pageTurnLabels.data(),
                     static_cast<int>(pageTurnLabels.size()), selectedPageTurnOption, [this](int idx) {
                       selectedPageTurnOption = idx;
                       requestUpdate();
                     });
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::NIGHT_MODE) {
    SETTINGS.screenInverted = SETTINGS.screenInverted == 0 ? 1 : 0;
    SETTINGS.saveToFile();
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::BLUETOOTH) {
    toggleBluetooth();
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::FRONTLIGHT) {
    const bool lightOn = !Frontlight.isOn();
    Frontlight.setOn(lightOn);
    SETTINGS.frontlightOn = lightOn ? 1 : 0;
    SETTINGS.saveToFile();
    requestUpdate();
    return;
  }

  finishWith(selectedAction);
}

bool EpubReaderMenuActivity::handleCustomInput() {
  return optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

bool EpubReaderMenuActivity::handleButtons() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (showMore) {
      showPage(false, pageCount);  // back to the main page, on the More row
    } else {
      closeCancelled();
    }
    return true;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateIndex(nav.selected);
    return true;
  }

  return false;
}

void EpubReaderMenuActivity::buildScreen(UiScreen& screen) {
  if (showMore) {
    catalogScreenHeader(screen, renderer, tr(STR_TOOL_MORE));
  } else {
    catalogScreenHeader(screen, renderer, tr(STR_MENU_TITLE), fui::bitmapFromIcon(icon_bookmark_32), ACTION_BOOKMARK);
    // Book title (24px semibold, up to two lines), then the chapter, then
    // "12/34 · 42%", centred under the header.
    const int16_t pad = screen.theme().headerSidePadding;
    const auto textBand = [&screen, pad](const char* text, fui::TextStyle style, const uint8_t maxLines,
                                         const int16_t gapAfter) {
      if (!text || !text[0]) return;
      style.align = fui::TextAlign::Center;
      style.maxLines = maxLines;
      const int16_t lh = screen.target().lineHeight(style.font);
      const int16_t width = static_cast<int16_t>(screen.body().width - 2 * pad);
      const int16_t textW = screen.target().measureText(style.font, text, style).width;
      const int lines = maxLines > 1 && textW > width ? maxLines : 1;
      const fui::Rect band = screen.takeTop(static_cast<int16_t>(lh * lines), gapAfter);
      screen.target().text(band.inset(fui::Insets{0, pad, 0, pad}), text, style);
    };
    fui::TextStyle titleText;
    titleText.font = fui::GfxRendererTarget::FONT_TITLE;  // 24px
    titleText.bold = true;
    textBand(title.c_str(), titleText, 2, 4);

    fui::TextStyle chapterText;
    chapterText.font = fui::GfxRendererTarget::FONT_BODY;  // 20px
    textBand(chapterTitle.c_str(), chapterText, 1, 2);

    std::string progressLine;
    if (totalPages > 0) progressLine = std::to_string(currentPage) + "/" + std::to_string(totalPages) + " \xC2\xB7 ";
    progressLine += std::to_string(bookProgressPercent) + "%";
    fui::TextStyle progressText;
    progressText.font = fui::GfxRendererTarget::FONT_LABEL;  // 16px
    textBand(progressLine.c_str(), progressText, 1, 24);

    // Go home: a full-width outline button at the foot of the page.
    const int16_t side = static_cast<int16_t>(UITheme::getInstance().getMetrics().contentSidePadding);
    const fui::Rect foot = screen.takeBottom(screen_blocks::BUTTON_HEIGHT + 20, 16);
    fui::ButtonProps home;
    home.label = tr(STR_GO_HOME_BUTTON);
    home.action = ACTION_HOME;
    home.styles = screen_blocks::buttonStyles(false);
    home.radius = screen_blocks::BUTTON_RADIUS;
    home.text.font = fui::GfxRendererTarget::FONT_BODY;  // 20px
    home.text.bold = true;
    home.text.align = fui::TextAlign::Center;
    screen.button(home, fui::Rect{static_cast<int16_t>(foot.x + side), foot.y,
                                  static_cast<int16_t>(foot.width - 2 * side), screen_blocks::BUTTON_HEIGHT});
  }

  for (int row = 0; row < pageCount; row++) {
    if (pageRows[row] == MORE_ROW) continue;
    const auto action = menuItems[pageRows[row]].action;
    if (action == MenuAction::ROTATE_SCREEN) {
      menuRowItems[row].value = I18N.get(orientationLabels[pendingOrientation]);
    } else if (action == MenuAction::AUTO_PAGE_TURN) {
      menuRowItems[row].value = pageTurnLabels[selectedPageTurnOption];
    } else if (action == MenuAction::NIGHT_MODE) {
      GUI.setCheckboxRow(menuRowItems[row], SETTINGS.screenInverted);
    } else if (action == MenuAction::BLUETOOTH) {
      GUI.setCheckboxRow(menuRowItems[row], SETTINGS.ble.enabled);
    } else if (action == MenuAction::FRONTLIGHT) {
      GUI.setCheckboxRow(menuRowItems[row], Frontlight.isOn());
    }
  }

  fui::ListProps props;
  props.items = menuRowItems;
  props.count = static_cast<uint16_t>(pageCount);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  settingsRowStyle(props);
  if (showMore) {
    props.rowHeight = 52;  // 20px rows, as on the More board
  } else {
    // Main page: 24px Medium labels in 60px rows with a chevron.
    props.labelText.font = fui::GfxRendererTarget::FONT_TITLE;
    props.labelText.bold = false;
    props.labelText.maxLines = 1;
  }
  syncListViewport(screen, props);
  screen.list(props);
}

void EpubReaderMenuActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;

  UiListActivity::render(std::move(lock));
}
