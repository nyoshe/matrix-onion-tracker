// Demo screen: a small list of mock .onion services with an up/down dot
// each. Stands in for real uptime checks until polling is wired up.

#include "../core/Color.h"
#include "../core/Fonts.h"
#include "../core/Screen.h"

class OnionStatus : public Screen {
 public:
  const char* name() const override { return "Onion Status"; }

  void draw(Display& display) override {
    display.setTextSize(1);
    display.setTextWrap(false);

    Fonts::Metrics fm = Fonts::use(display, Fonts::Target::kOnion);
    int pitch = fm.height + 3;
    for (int i = 0; i < kCount; i++) {
      int top = 2 + i * pitch;
      display.setTextColor(0xFFFF);
      display.setCursor(2, top + fm.baselineDrop);
      display.print(kMockSites[i].label);

      uint16_t dot = kMockSites[i].up ? levelColor(0.0f) : levelColor(1.0f);
      display.fillCircle(PANEL_WIDTH - 6, top + fm.height / 2, 2, dot);
    }
    Fonts::restore(display);
  }

 private:
  struct Site {
    const char* label;
    bool up;
  };

  static constexpr Site kMockSites[] = {
      {"relay-1", true},
      {"relay-2", true},
      {"market-x", false},
  };
  static constexpr int kCount = sizeof(kMockSites) / sizeof(kMockSites[0]);
};

REGISTER_SCREEN(OnionStatus, 11 + MAX_TRACKED_COINS);
