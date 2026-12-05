#include "Fonts.h"

#include <Fonts/Org_01.h>
#include <Fonts/Picopixel.h>
#include <Fonts/Tiny3x3a2pt7b.h>
#include <Fonts/TomThumb.h>
#include <Preferences.h>

namespace {

struct Entry {
  const char* label;
  const GFXfont* font;  // nullptr = Adafruit_GFX's built-in 5x7
  int fixedHeight;      // >0 overrides measured height (built-in measures 8, draws 7)
};

const Entry kFonts[] = {
    {"Tom Thumb", &TomThumb, 0},
    {"Picopixel", &Picopixel, 0},
    {"Org 01", &Org_01, 0},
    {"Tiny 3x3", &Tiny3x3a2pt7b, 0},
    {"Built-in 5x7", nullptr, 7},
};
constexpr int kFontCount = sizeof(kFonts) / sizeof(kFonts[0]);
constexpr int kDefaultFont = 4;  // built-in 5x7, as before this was selectable

Preferences prefs;
int current = kDefaultFont;

}  // namespace

void Fonts::begin() {
  prefs.begin("fonts", false);
  current = prefs.getInt("coin", kDefaultFont);
  if (current < 0 || current >= kFontCount) current = kDefaultFont;
}

int Fonts::count() { return kFontCount; }

const char* Fonts::label(int i) { return kFonts[i].label; }

int Fonts::index() { return current; }

void Fonts::setIndex(int i) {
  if (i < 0 || i >= kFontCount || i == current) return;
  current = i;
  prefs.putInt("coin", i);
}

Fonts::Metrics Fonts::use(Display& display) {
  const Entry& e = kFonts[current];
  display.setFont(e.font);
  display.setTextSize(1);
  // Bounds of a reference string with no descenders, drawn at baseline y=0
  // (top y=0 for the built-in font): y1 is then the offset up to the top.
  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds("BTC+0.1%", 0, 0, &x1, &y1, &w, &h);
  Metrics m;
  m.height = e.fixedHeight > 0 ? e.fixedHeight : (int)h;
  m.baselineDrop = e.font ? -y1 : 0;
  return m;
}

void Fonts::restore(Display& display) { display.setFont(&TomThumb); }
