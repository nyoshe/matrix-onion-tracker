#pragma once

#include "Matrix.h"

// Selectable fonts, chosen per screen group from the menu and persisted in
// NVS. Anything not listed here (the clock's digits, QR/network text, the
// date) stays fixed.
namespace Fonts {
enum class Target {
  kClock,  // coin rows on Time + Change
  kGraph,  // header line on the coin charts
  kMenu,   // menu list and value pages
  kOnion,  // Onion Status rows
  kCount,
};

void begin();  // call once from setup()

int count();
const char* label(int i);  // menu value, e.g. "Picopixel"
int targetCount();
const char* targetLabel(Target t);
int index(Target t);
void setIndex(Target t, int i);  // persists and applies immediately

struct Metrics {
  int height;        // px from the top of caps/digits to their baseline
  int baselineDrop;  // add to a row's top to get setCursor's y
};

// Selects `t`'s font on `display` (setFont) and returns its metrics. Call
// restore() when done to put back the global TomThumb. Text width: use
// display.getTextBounds().
Metrics use(Display& display, Target t);
// Same, for an explicit font index (e.g. the menu's live preview).
Metrics useIndex(Display& display, int fontIndex);
void restore(Display& display);
}  // namespace Fonts
