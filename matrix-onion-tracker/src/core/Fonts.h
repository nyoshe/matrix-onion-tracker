#pragma once

#include "Matrix.h"

// Selectable font for the coin rows on the Time+Change screen, persisted in
// NVS and chosen from the menu. Everything else stays on TomThumb.
namespace Fonts {
void begin();  // call once from setup()

int count();
const char* label(int i);  // menu value, e.g. "Picopixel"
int index();
void setIndex(int i);  // persists and applies immediately

struct Metrics {
  int height;        // px from the top of caps/digits to their baseline
  int baselineDrop;  // add to a row's top to get setCursor's y
};

// Selects the chosen font on `display` (setFont; caller restores TomThumb via
// restore()) and returns its metrics. Text width: use display.getTextBounds().
Metrics use(Display& display);
void restore(Display& display);
}  // namespace Fonts
