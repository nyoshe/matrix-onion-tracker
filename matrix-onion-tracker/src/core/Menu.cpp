#include "Menu.h"

#include <stdio.h>

#include "../config.h"
#include "Clock.h"
#include "Color.h"
#include "Fonts.h"
#include "Nav.h"
#include "NetworkView.h"
#include "Screen.h"

namespace {

enum class Kind { kScreen, kBrightness, kTimezone, kFontMenuEntry, kFontClock, kFontGraph, kFontMenu, kFontOnion, kNetwork, kBack };
struct Item {
  const char* label;
  Kind kind;
};
constexpr Item kMainItems[] = {
    {"Screen", Kind::kScreen},
    {"Brightness", Kind::kBrightness},
    {"Timezone", Kind::kTimezone},
    {"Font", Kind::kFontMenuEntry},  // opens the font submenu
    {"Network", Kind::kNetwork},
    {"Back", Kind::kBack},
};
constexpr Item kFontItems[] = {
    {"Clock", Kind::kFontClock},
    {"Graph", Kind::kFontGraph},
    {"Menu", Kind::kFontMenu},
    {"Onion", Kind::kFontOnion},
    {"Back", Kind::kBack},  // up one level
};

// Menu levels: 0 = main list, 1 = the Font submenu.
struct List {
  const Item* items;
  int count;
};
constexpr List kLists[] = {
    {kMainItems, sizeof(kMainItems) / sizeof(kMainItems[0])},
    {kFontItems, sizeof(kFontItems) / sizeof(kFontItems[0])},
};

enum class State { kClosed, kBrowsing, kEditing, kClosing };
State state = State::kClosed;
int depth = 0;           // list currently browsed/edited
int selectedAt[2] = {0, 0};  // highlight per list, so Back returns to "Font"
int& selected() { return selectedAt[depth]; }
const Item& currentItem() { return kLists[depth].items[selectedAt[depth]]; }

// Slide transitions between the screen and the menu pages. The menu list
// enters from the right, an edit page pushes the list off to the left, and
// closing sends the list back out to the right. Entering a submenu behaves
// like an edit page (old list left, new list from the right); leaving reverses.
enum class Trans { kNone, kOpen, kToEdit, kToList, kToSub, kFromSub, kClose };
constexpr uint32_t kAnimMs = 180;
Trans trans = Trans::kNone;
uint32_t animStartMs = 0;

void startTrans(Trans t) {
  trans = t;
  animStartMs = millis();
}

// Eased progress of the running transition, 0..1 (1 once it's over).
float transProgress() {
  if (trans == Trans::kNone) return 1.0f;
  uint32_t elapsed = millis() - animStartMs;
  if (elapsed >= kAnimMs) return 1.0f;
  float t = (float)elapsed / kAnimMs;
  return 1.0f - (1.0f - t) * (1.0f - t);  // ease-out
}

// Proper modulo: result always in [0, n), even for negative `value`
// (`value % n` alone keeps the sign of `value` in C++, which would index
// kItems with a negative subscript).
int wrapIndex(int value, int n) { return ((value % n) + n) % n; }

// Font items edit one Fonts::Target each; returns false for other kinds.
bool fontTarget(Kind kind, Fonts::Target* out) {
  switch (kind) {
    case Kind::kFontClock: *out = Fonts::Target::kClock; return true;
    case Kind::kFontGraph: *out = Fonts::Target::kGraph; return true;
    case Kind::kFontMenu: *out = Fonts::Target::kMenu; return true;
    case Kind::kFontOnion: *out = Fonts::Target::kOnion; return true;
    default: return false;
  }
}

void applyStep(Kind kind, int steps) {
  Fonts::Target target;
  if (fontTarget(kind, &target)) {
    Fonts::setIndex(target, wrapIndex(Fonts::index(target) + steps, Fonts::count()));
    return;
  }
  switch (kind) {
    case Kind::kScreen:
      Nav::selectScreen(Nav::currentScreen() + steps);
      break;
    case Kind::kBrightness:
      Matrix::setBrightness(
          (uint8_t)clampInt((int)Matrix::brightness() + steps * MENU_BRIGHTNESS_STEP, 0, 255));
      break;
    case Kind::kTimezone:
      Clock::setZoneIndex(wrapIndex(Clock::zoneIndex() + steps, Clock::zoneCount()));
      break;
    case Kind::kFontMenuEntry:  // opens a submenu, not editable
    case Kind::kNetwork:        // a view, not an editable value; turning does nothing
    case Kind::kBack:
      break;
  }
}

void valueText(Kind kind, char* out, size_t outLen) {
  switch (kind) {
    case Kind::kScreen:
      snprintf(out, outLen, "%s", Screens::get(Nav::currentScreen())->name());
      break;
    case Kind::kBrightness:
      snprintf(out, outLen, "%u", Matrix::brightness());
      break;
    case Kind::kTimezone:
      snprintf(out, outLen, "%s", Clock::zoneLabel(Clock::zoneIndex()));
      break;
    case Kind::kFontClock:
    case Kind::kFontGraph:
    case Kind::kFontMenu:
    case Kind::kFontOnion: {
      Fonts::Target target;
      fontTarget(kind, &target);
      snprintf(out, outLen, "%s", Fonts::label(Fonts::index(target)));
      break;
    }
    case Kind::kFontMenuEntry:
    case Kind::kNetwork:  // drawn separately by NetworkView::draw(), not via this
    case Kind::kBack:
      out[0] = '\0';
      break;
  }
}

}  // namespace

bool Menu::update(int steps, bool click) {
  if (trans != Trans::kNone && transProgress() >= 1.0f) {
    if (trans == Trans::kClose) state = State::kClosed;
    trans = Trans::kNone;
  }
  switch (state) {
    case State::kClosed:
      if (steps) Nav::selectScreen(Nav::currentScreen() + steps);
      if (click) {
        state = State::kBrowsing;
        depth = 0;
        selectedAt[0] = 0;
        startTrans(Trans::kOpen);
      }
      break;

    case State::kClosing:  // input is ignored while the menu slides away
      break;

    case State::kBrowsing:
      if (steps) selected() = wrapIndex(selected() + steps, kLists[depth].count);
      if (click) {
        Kind kind = currentItem().kind;
        if (kind == Kind::kBack && depth > 0) {
          depth--;
          startTrans(Trans::kFromSub);
        } else if (kind == Kind::kBack) {
          state = State::kClosing;
          startTrans(Trans::kClose);
        } else if (kind == Kind::kFontMenuEntry) {
          depth = 1;
          selectedAt[1] = 0;
          startTrans(Trans::kToSub);
        } else {
          state = State::kEditing;
          startTrans(Trans::kToEdit);
          if (kind == Kind::kNetwork) NetworkView::reset();
        }
      }
      break;

    case State::kEditing:
      if (steps) applyStep(currentItem().kind, steps);
      if (click) {
        state = State::kBrowsing;
        startTrans(Trans::kToList);
      }
      break;
  }
  return state != State::kClosed;
}

namespace {

void drawScreenPicker(Display& display, int ox) {
  int count = (int)Screens::count();
  if (count == 0) return;
  int sel = clampInt(Nav::currentScreen(), 0, count - 1);
  Fonts::Metrics fm = Fonts::use(display, Fonts::Target::kMenu);
  int rowHeight = fm.height + 1;
  int visibleRows = PANEL_HEIGHT / rowHeight;
  int first = sel >= visibleRows ? sel - visibleRows + 1 : 0;
  for (int i = first; i < first + visibleRows && i < count; i++) {
    bool isSelected = (i == sel);
    display.setTextColor(isSelected ? hueColor(0.12f) : 0xFFFF);
    display.setCursor(1 + ox, 1 + (i - first) * rowHeight + fm.baselineDrop);
    display.print(isSelected ? "> " : "  ");
    display.print(Screens::get(i)->name());
  }
  Fonts::restore(display);
}


// The value-editing page, drawn `ox` pixels from its resting position.
// The Network view draws itself at fixed coordinates, so it only appears once
// it's settled (ox == 0) rather than sliding.
void drawEditPage(Display& display, int ox) {
  if (currentItem().kind == Kind::kScreen) {
    drawScreenPicker(display, ox);
    return;
  }
  if (currentItem().kind == Kind::kNetwork) {
    if (ox == 0) NetworkView::draw(display);
    return;
  }
  char value[24];
  valueText(currentItem().kind, value, sizeof(value));
  Fonts::Metrics fm = Fonts::use(display, Fonts::Target::kMenu);
  display.setTextColor(0xFFFF);
  display.setCursor(2 + ox, 2 + fm.baselineDrop);
  display.print(currentItem().label);
  display.setTextColor(hueColor(0.5f));  // cyan: editing this value live
  display.setCursor(2 + ox, 12 + fm.baselineDrop);
  display.print(value);
  Fonts::restore(display);

  Fonts::Target target;
  if (fontTarget(currentItem().kind, &target)) {  // live preview in the chosen font
    Fonts::Metrics pm = Fonts::useIndex(display, Fonts::index(target));
    display.setTextColor(0xFFFF);
    display.setCursor(2 + ox, 22 + pm.baselineDrop);
    display.print("BTC +1.2%");
    Fonts::restore(display);
  }
}

void drawListPage(Display& display, int ox, int listDepth) {
  const List& list = kLists[listDepth];
  int sel = selectedAt[listDepth];
  Fonts::Metrics fm = Fonts::use(display, Fonts::Target::kMenu);
  int rowHeight = fm.height + 1;
  int visibleRows = PANEL_HEIGHT / rowHeight;  // the list scrolls to follow the highlight
  int first = sel >= visibleRows ? sel - visibleRows + 1 : 0;
  for (int i = first; i < first + visibleRows && i < list.count; i++) {
    bool isSelected = (i == sel);
    display.setTextColor(isSelected ? hueColor(0.12f) : 0xFFFF);  // amber highlight
    display.setCursor(1 + ox, 1 + (i - first) * rowHeight + fm.baselineDrop);
    display.print(isSelected ? "> " : "  ");
    display.print(list.items[i].label);
  }
  Fonts::restore(display);
}

}  // namespace

void Menu::draw(Display& display) {
  display.setTextSize(1);
  display.setTextWrap(false);

  int travel = (int)((1.0f - transProgress()) * PANEL_WIDTH + 0.5f);  // px still to go
  switch (trans) {
    case Trans::kOpen:
      drawListPage(display, travel, depth);
      return;
    case Trans::kToEdit:
      drawListPage(display, travel - PANEL_WIDTH, depth);  // leaving to the left
      drawEditPage(display, travel);
      return;
    case Trans::kToList:
      drawEditPage(display, PANEL_WIDTH - travel);  // leaving to the right
      drawListPage(display, -travel, depth);
      return;
    case Trans::kToSub:
      drawListPage(display, travel - PANEL_WIDTH, 0);  // main list leaving left
      drawListPage(display, travel, 1);
      return;
    case Trans::kFromSub:
      drawListPage(display, PANEL_WIDTH - travel, 1);  // submenu leaving right
      drawListPage(display, -travel, 0);
      return;
    case Trans::kClose:
      drawListPage(display, PANEL_WIDTH - travel, depth);
      return;
    case Trans::kNone:
      break;
  }

  if (state == State::kEditing) drawEditPage(display, 0);
  else drawListPage(display, 0, depth);
}
