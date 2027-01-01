#include <string.h>
#include <stdio.h>

#include "../core/Color.h"
#include "../core/Fonts.h"
#include "../core/OnionFeed.h"
#include "../core/OnionStore.h"
#include "../core/Screen.h"


class OnionListScreen : public Screen {
 public:
  OnionListScreen() { reset(); }

  const char* name() const override { return "Onion Overview"; }
  bool enabled() const override { return OnionStore::count() > 0; }
  void reset() override {
    scroll_ = 0;
    scrollTick_ = 0;
    pauseUntilMs_ = 0;
    for (int i = 0; i < MAX_ONION_LINKS; i++) labelScroll_[i] = PANEL_WIDTH;
  }

  void draw(Display& display) override {
    display.setTextSize(1);
    display.setTextWrap(false);
    Fonts::Metrics fm = Fonts::use(display, Fonts::Target::kOnion);
    const int pitch = fm.height + 1;
    int count = OnionStore::count();
    int scrollMax = (count - 1) * pitch + fm.height - PANEL_HEIGHT;
    if (scrollMax < 0) scrollMax = 0;
    scroll_ = clampInt(scroll_, 0, scrollMax);
    if (scrollMax > 0) advanceScroll(scrollMax);

    for (int i = 0; i < count; i++) {
      int top = i * pitch - scroll_;
      if (top >= PANEL_HEIGHT || top + fm.height <= 0) continue;

      char label[OnionStore::kLabelLen];
      snprintf(label, sizeof(label), "%s", OnionStore::label(i));
      OnionFeed::History h = OnionFeed::history(OnionStore::url(i));
      const char* status = "--";
      uint16_t statusColor = dim565(0xFFFF, 0.4f);
      if (h.valid && h.count > 0) {
        if (h.samples[h.count - 1] == 1) {
          status = "UP";
          statusColor = levelColor(0.0f);
        } else if (h.samples[h.count - 1] == 0) {
          status = "DOWN";
          statusColor = levelColor(1.0f);
        }
      }

      int16_t bx, by;
      uint16_t bw, bh;
      display.getTextBounds(status, 0, 0, &bx, &by, &bw, &bh);
      int statusX = PANEL_WIDTH - 1 - (int)bx - (int)bw;
      int labelWidth = statusX - 3;

      display.getTextBounds(label, 0, 0, &bx, &by, &bw, &bh);
      int x;
      if ((int)bw <= labelWidth) {
        x = 1;
        labelScroll_[i] = PANEL_WIDTH;
      } else {
        x = labelScroll_[i];
        labelScroll_[i] = labelScroll_[i] <= -(int)bw ? PANEL_WIDTH : labelScroll_[i] - 1;
      }
      display.setTextColor(0xFFFF);
      display.setCursor(x, top + fm.baselineDrop);
      display.print(label);

      // Keep the status column clear while a long label scrolls underneath it.
      int maskX = statusX - 1;
      if (maskX < 1) maskX = 1;
      display.fillRect(maskX, top, PANEL_WIDTH - maskX, fm.height, 0);
      display.setTextColor(statusColor);
      display.setCursor(statusX, top + fm.baselineDrop);
      display.print(status);
    }
    Fonts::restore(display);
  }

 private:
  void advanceScroll(int scrollMax) {
    if (pauseUntilMs_) {
      if (millis() >= pauseUntilMs_) {
        scroll_ = 0;
        pauseUntilMs_ = 0;
      }
      return;
    }
    if (++scrollTick_ < 2) return;
    scrollTick_ = 0;
    scroll_++;
    if (scroll_ >= scrollMax) pauseUntilMs_ = millis() + 2000;
  }

  int scroll_ = 0;
  uint8_t scrollTick_ = 0;
  uint32_t pauseUntilMs_ = 0;
  int labelScroll_[MAX_ONION_LINKS];
};
namespace {
OnionListScreen onionListScreen;
ScreenRegistrar onionListRegistrar(&onionListScreen, 11 + MAX_TRACKED_COINS);
}  // namespace

static_assert(MAX_ONION_LINKS > 0, "MAX_ONION_LINKS must be positive");
