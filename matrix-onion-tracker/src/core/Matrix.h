#pragma once

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

// The HUB75 panel with horizontal and vertical shifts: while either shift is
// nonzero everything drawn is moved and clipped to the panel, so a screen can
// be slid on or off by drawing it with a changing shift (see the screen
// transitions in the sketch's loop()). fillScreen is never shifted. It's an
// Adafruit_GFX, so lines, circles, text etc. work.
class Display : public MatrixPanel_I2S_DMA {
 public:
  using MatrixPanel_I2S_DMA::MatrixPanel_I2S_DMA;
  using MatrixPanel_I2S_DMA::drawFastHLine;
  using MatrixPanel_I2S_DMA::drawFastVLine;
  using MatrixPanel_I2S_DMA::drawPixel;
  using MatrixPanel_I2S_DMA::fillRect;

  void setShiftX(int dx) { shiftX_ = dx; }
  void setShiftY(int dy) { shiftY_ = dy; }

  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    x += shiftX_;
    y += shiftY_;
    if (x < 0 || x >= width() || y < 0 || y >= height()) return;
    MatrixPanel_I2S_DMA::drawPixel(x, y, color);
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override {
    if (!clipRect(x, y, w, h)) return;
    MatrixPanel_I2S_DMA::fillRect(x, y, w, h, color);
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override {
    int16_t h = 1;
    if (!clipRect(x, y, w, h)) return;
    MatrixPanel_I2S_DMA::drawFastHLine(x, y, w, color);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override {
    int16_t w = 1;
    if (!clipRect(x, y, w, h)) return;
    MatrixPanel_I2S_DMA::drawFastVLine(x, y, h, color);
  }

 private:
  // Shifts and clips [pos, pos+length) to one panel axis.
  bool clipSpan(int16_t& pos, int16_t& length, int shift, int limit) const {
    int p0 = pos + shift;
    int p1 = p0 + length;
    if (p0 < 0) p0 = 0;
    if (p1 > limit) p1 = limit;
    if (p1 <= p0) return false;
    pos = p0;
    length = p1 - p0;
    return true;
  }

  bool clipRect(int16_t& x, int16_t& y, int16_t& w, int16_t& h) const {
    return clipSpan(x, w, shiftX_, width()) &&
           clipSpan(y, h, shiftY_, height());
  }

  int shiftX_ = 0;
  int shiftY_ = 0;
};

// All text uses TomThumb (3x5 glyphs, 4px advance), set in Matrix::begin().
// With a custom GFX font, setCursor's y is the text baseline, not the top.
constexpr int FONT_ADVANCE = 4;
constexpr int FONT_ASCENT  = 5;  // baseline sits this far below a line's top

namespace Matrix {
// Initialises the panel (double buffered) or halts if it can't.
Display& begin();

// Runtime brightness (0-255), adjustable from the on-screen menu.
void setBrightness(uint8_t level);
uint8_t brightness();
}  // namespace Matrix
