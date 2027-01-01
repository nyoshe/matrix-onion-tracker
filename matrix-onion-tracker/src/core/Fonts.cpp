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
constexpr int kTargetCount = (int)Fonts::Target::kCount;

struct TargetInfo {
  const char* key;   // NVS key
  const char* label;
  int defaultFont;
};
// Defaults match what each screen used before the fonts were selectable.
const TargetInfo kTargets[kTargetCount] = {
    {"coin", "Clock", 4},   // clock: built-in 5x7
    {"graph", "Graph", 0},  // Tom Thumb
    {"menu", "Menu", 0},
    {"onion", "Onion", 0},
};

Preferences prefs;
int current[kTargetCount];

}  // namespace

void Fonts::begin() {
  prefs.begin("fonts", false);
  for (int t = 0; t < kTargetCount; t++) {
    current[t] = prefs.getInt(kTargets[t].key, kTargets[t].defaultFont);
    if (current[t] < 0 || current[t] >= kFontCount) current[t] = kTargets[t].defaultFont;
  }
}

int Fonts::count() { return kFontCount; }

const char* Fonts::label(int i) { return kFonts[i].label; }
int Fonts::targetCount() { return kTargetCount; }

const char* Fonts::targetLabel(Target t) { return kTargets[(int)t].label; }

int Fonts::index(Target t) { return current[(int)t]; }

void Fonts::setIndex(Target t, int i) {
  if (i < 0 || i >= kFontCount || i == current[(int)t]) return;
  current[(int)t] = i;
  prefs.putInt(kTargets[(int)t].key, i);
}

Fonts::Metrics Fonts::use(Display& display, Target t) { return useIndex(display, current[(int)t]); }

Fonts::Metrics Fonts::useIndex(Display& display, int fontIndex) {
  const Entry& e = kFonts[fontIndex];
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
