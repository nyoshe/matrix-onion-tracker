// Time + 24h change per tracked coin: clock on top (see core/Clock), then
// one row per coin. Up to 2 rows fit under the header; more coins scroll
// through vertically with a pause at the end.

#include <stdio.h>
#include <string.h>

#include <Fonts/TomThumb.h>

#include "../core/Clock.h"
#include "../core/Color.h"
#include "../core/CoinStore.h"
#include "../core/Fonts.h"
#include "../core/PriceFeed.h"
#include "../core/Screen.h"

namespace {
// Coin rows use the font picked in the menu (core/Fonts); how many fit under
// the clock depends on its height. A row is only drawn while fully visible.
constexpr int kAreaTop = 16;  // top of the coin area, just under the clock
constexpr int kRowGap = 2;
constexpr uint32_t kScrollStepFrames = 2;  // 1px every 2nd frame (~15px/s at 30fps)
constexpr uint32_t kEndPauseMs = 2000;

// Rounded 9x13 digits (2px strokes, trimmed corners), one row per uint16_t
// with bit 8 = leftmost pixel. TomThumb scaled 3x was blocky.
constexpr int kGlyphW = 9;
constexpr int kGlyphH = 13;
constexpr int kDigitPitch = kGlyphW + 1;
constexpr int kColonW = 4;
constexpr int kClockTop = 1;
constexpr uint32_t kBlinkHalfPeriodMs = 500;  // colon on for 500ms, off for 500ms
constexpr uint16_t kDigits[10][kGlyphH] = {
    {0x0FE, 0x1FF, 0x1C7, 0x1C7, 0x1C7, 0x1C7, 0x1C7, 0x1C7, 0x1C7, 0x1C7, 0x1C7, 0x1FF, 0x0FE},  // 0
    {0x038, 0x078, 0x0D8, 0x018, 0x018, 0x018, 0x018, 0x018, 0x018, 0x018, 0x018, 0x018, 0x018},  // 1
    {0x0FE, 0x1FF, 0x1C7, 0x007, 0x007, 0x00E, 0x03C, 0x070, 0x0E0, 0x1C0, 0x1C0, 0x1FF, 0x1FF},  // 2
    {0x0FE, 0x1FF, 0x1C7, 0x007, 0x007, 0x07E, 0x07E, 0x007, 0x007, 0x007, 0x1C7, 0x1FF, 0x0FE},  // 3
    {0x007, 0x00F, 0x01F, 0x037, 0x077, 0x0E7, 0x1C7, 0x1FF, 0x1FF, 0x007, 0x007, 0x007, 0x007},  // 4
    {0x1FF, 0x1FF, 0x1C0, 0x1C0, 0x1C0, 0x1FE, 0x1FF, 0x007, 0x007, 0x007, 0x1C7, 0x1FF, 0x0FE},  // 5
    {0x0FE, 0x1FF, 0x1C7, 0x1C0, 0x1C0, 0x1FE, 0x1FF, 0x1C7, 0x1C7, 0x1C7, 0x1C7, 0x1FF, 0x0FE},  // 6
    {0x1FF, 0x1FF, 0x007, 0x007, 0x00E, 0x00E, 0x01C, 0x01C, 0x038, 0x038, 0x038, 0x038, 0x038},  // 7
    {0x0FE, 0x1FF, 0x1C7, 0x1C7, 0x1C7, 0x0FE, 0x0FE, 0x1C7, 0x1C7, 0x1C7, 0x1C7, 0x1FF, 0x0FE},  // 8
    {0x0FE, 0x1FF, 0x1C7, 0x1C7, 0x1C7, 0x1FF, 0x0FF, 0x007, 0x007, 0x007, 0x1C7, 0x1FF, 0x0FE},  // 9
};

void drawGlyphDigit(Display& display, int x, int y, int d, uint16_t color) {
  for (int row = 0; row < kGlyphH; row++) {
    uint16_t bits = kDigits[d][row];
    for (int col = 0; col < kGlyphW; col++) {
      if (bits & (1 << (kGlyphW - 1 - col))) display.drawPixel(x + col, y + row, color);
    }
  }
}

// "HH:MM" (or "--:--" before NTP sync), flush right so the date fits on the left.
void drawClock(Display& display, const char* text, uint16_t color) {
  int x = PANEL_WIDTH - (4 * kDigitPitch - 1 + kColonW);
  for (const char* c = text; *c; c++) {
    if (*c == ':') {
      if ((millis() / kBlinkHalfPeriodMs) % 2 == 0) {  // colon blinks 1Hz
        display.fillRect(x + 1, kClockTop + 3, 2, 2, color);
        display.fillRect(x + 1, kClockTop + 8, 2, 2, color);
      }
      x += kColonW;
    } else if (*c == '-') {
      display.fillRect(x + 1, kClockTop + 5, kGlyphW - 2, 3, color);
      x += kDigitPitch;
    } else if (*c >= '0' && *c <= '9') {
      drawGlyphDigit(display, x, kClockTop, *c - '0', color);
      x += kDigitPitch;
    }
  }
}
}  // namespace

class TimeCoinsScreen : public Screen {
 public:
  const char* name() const override { return "Time + Change"; }
  void reset() override {
    scroll_ = 0;
    scrollTick_ = 0;
    pauseUntilMs_ = 0;
  }

  void draw(Display& display) override {
    display.setTextWrap(false);

    char timeBuf[12];
    Clock::timeText(timeBuf, sizeof(timeBuf));
    drawClock(display, timeBuf, 0xFFFF);

    // Weekday over MM/DD in TomThumb, left of the clock (5 chars x 4px = 20px).
    char dayBuf[8], dateBuf[8];
    Clock::dayText(dayBuf, sizeof(dayBuf));
    Clock::dateText(dateBuf, sizeof(dateBuf));
    display.setTextColor(dim565(0xFFFF, 0.6f));
    display.setCursor(0, kClockTop + 5);
    display.print(dayBuf);
    display.setCursor(0, kClockTop + 12);
    display.print(dateBuf);
    Fonts::Metrics fm = Fonts::use(display, Fonts::Target::kClock);
    const int pitch = fm.height + kRowGap;

    int count = CoinStore::count();
    int scrollMax = pitch * (count - 1) - (PANEL_HEIGHT - kAreaTop - fm.height);
    if (scrollMax < 0) scrollMax = 0;
    scroll_ = clampInt(scroll_, 0, scrollMax);  // coin removed mid-scroll
    if (count > 0 && scrollMax > 0) advanceScroll(scrollMax);

    for (int i = 0; i < count; i++) {
      int top = kAreaTop + i * pitch - scroll_;
      if (top < kAreaTop || top + fm.height > PANEL_HEIGHT) continue;  // scrolled away
      int baseline = top + fm.baselineDrop;

      PriceFeed::Price price = PriceFeed::price(CoinStore::id(i));
      display.setTextColor(0xFFFF);
      display.setCursor(1, baseline);
      display.print(CoinStore::symbol(i));

      char changeBuf[12];
      if (!price.valid) {
        display.setTextColor(dim565(0xFFFF, 0.4f));
        snprintf(changeBuf, sizeof(changeBuf), "--");
      } else {
        display.setTextColor(price.change24h >= 0 ? levelColor(0.0f) : levelColor(1.0f));
        if (price.change24h >= 0) {
          snprintf(changeBuf, sizeof(changeBuf), price.change24h >= 100 ? "%.0f%%" : "%+.1f%%",
                   price.change24h);
        } else {
          snprintf(changeBuf, sizeof(changeBuf), price.change24h <= -100 ? "%.0f%%" : "%.1f%%",
                   price.change24h);
        }
      }
      int16_t bx, by;
      uint16_t bw, bh;
      display.getTextBounds(changeBuf, 0, 0, &bx, &by, &bw, &bh);
      display.setCursor(PANEL_WIDTH - 1 - bx - (int)bw, baseline);
      display.print(changeBuf);
    }
    Fonts::restore(display);  // global font for other screens
  }

 private:
  // Steps down one pixel every kScrollStepFrames frames, holds at the end
  // for kEndPauseMs, then loops back to the top.
  void advanceScroll(int scrollMax) {
    if (pauseUntilMs_) {
      if (millis() >= pauseUntilMs_) {
        scroll_ = 0;
        pauseUntilMs_ = 0;
      }
      return;
    }
    if (++scrollTick_ < kScrollStepFrames) return;
    scrollTick_ = 0;
    scroll_++;
    if (scroll_ >= scrollMax) pauseUntilMs_ = millis() + kEndPauseMs;
  }

  int scroll_ = 0;
  uint8_t scrollTick_ = 0;
  uint32_t pauseUntilMs_ = 0;
};

REGISTER_SCREEN(TimeCoinsScreen, 10 + MAX_TRACKED_COINS);

