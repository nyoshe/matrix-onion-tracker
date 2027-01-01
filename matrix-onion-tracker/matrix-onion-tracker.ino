// Crypto price + onion-link status board: ELEGOO ESP-WROOM-32 + Waveshare
// 64x32 HUB75 matrix + KY-040 rotary encoder. Same panel wiring as
// led-matrix-audio-visualizer, minus the sound detector -- this one polls
// prices and .onion uptime over WiFi instead of listening to a mic.
//
// Each tracked coin (config portal, defaults to BTC/XMR) gets a real
// candlestick chart; onion links appear in one scrolling status list.
// Polling uses a configurable checker API over WiFi. WiFi connects to a saved network
// automatically, or falls back to an access point with a web config portal
// to add one -- see README.md for the full reference.

#include "src/config.h"
#include "src/core/Clock.h"
#include "src/core/Fonts.h"
#include "src/core/CoinStore.h"
#include "src/core/ConfigPortal.h"
#include "src/core/Encoder.h"
#include "src/core/Matrix.h"
#include "src/core/Menu.h"
#include "src/core/Nav.h"
#include "src/core/Net.h"
#include "src/core/NetworkStore.h"
#include "src/core/PriceFeed.h"
#include "src/core/OnionFeed.h"
#include "src/core/OnionStore.h"
#include "src/core/Screen.h"

Display* display = nullptr;
uint32_t lastSwitchMs = 0;
float measuredRenderFps = 0;
bool encoderDebug = false;

// Serial-driven stand-ins for the encoder, for testing the menu without one
// attached or in hand: '<'/'>' turn, 'c' clicks.
int debugSteps = 0;
bool debugClick = false;

void handleButton() {  // BOOT button: jumps straight to the next screen
  static bool wasPressed = false;
  static uint32_t lastChangeMs = 0;
  bool pressed = digitalRead(Pins::BUTTON) == LOW;
  if (pressed != wasPressed && millis() - lastChangeMs > 30) {  // debounce
    lastChangeMs = millis();
    wasPressed = pressed;
    if (pressed) {
      Nav::selectScreen(Nav::currentScreen() + 1);
      lastSwitchMs = millis();
    }
  }
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'n') { Nav::selectScreen(Nav::currentScreen() + 1); lastSwitchMs = millis(); }
    else if (c == 'p') { Nav::selectScreen(Nav::currentScreen() + (int)Screens::count() - 1); lastSwitchMs = millis(); }
    else if (c == 'l') Nav::listScreens();
    else if (c == 'd') Serial.printf("render %.1f fps\n", measuredRenderFps);
    else if (c == 'e') { encoderDebug = !encoderDebug; Serial.printf("encoder debug %s\n", encoderDebug ? "on" : "off"); }
    else if (c == '<') debugSteps -= 1;
    else if (c == '>') debugSteps += 1;
    else if (c == 'c') debugClick = true;
    else if (c >= '0' && c <= '9' && (c - '0') < (int)Screens::count()) {
      Nav::selectScreen(c - '0');
      lastSwitchMs = millis();
    }
  }
}

void measureRenderFps() {
  static uint32_t windowStartMs = millis();
  static uint32_t frames = 0;
  frames++;
  uint32_t elapsed = millis() - windowStartMs;
  if (elapsed >= 1000) {
    measuredRenderFps = frames * 1000.0f / elapsed;
    frames = 0;
    windowStartMs += elapsed;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(Pins::BUTTON, INPUT_PULLUP);

  display = &Matrix::begin();
  Encoder::begin();
  NetworkStore::begin();
  Net::begin();
  Clock::begin();
  Fonts::begin();
  CoinStore::begin();
  OnionStore::begin();
  ConfigPortal::begin();
  PriceFeed::begin();
  OnionFeed::begin();

  if (Screens::count() == 0) {
    Serial.println("No screens registered");
    while (true) delay(1000);
  }
  Serial.println("Crypto/onion board running");
  Nav::begin();
  Nav::listScreens();
}

void loop() {
  handleButton();
  handleSerial();

  Net::poll();
  ConfigPortal::poll();

  Encoder::pollButton();
  int steps = -Encoder::takeSteps() + debugSteps;
  bool click = Encoder::takeClick() || debugClick;
  debugSteps = 0;
  debugClick = false;
  if (encoderDebug && (steps || click)) Serial.printf("encoder steps=%d click=%d\n", steps, click);

  bool menuOpen = Menu::update(steps, click);
  if (!menuOpen && AUTO_CYCLE_MS && millis() - lastSwitchMs >= AUTO_CYCLE_MS) {
    Nav::selectScreen(Nav::currentScreen() + 1);
    lastSwitchMs = millis();
  }

  // Deleting a tracked coin can shrink Screens::count() out from under the
  // currently active screen (e.g. its chart slot), so reclamp before using it.
  if (Nav::currentScreen() >= (int)Screens::count()) Nav::selectScreen(0);

  // Slide between screens when the active one changes with the menu closed.
  static int shownScreen = -1;
  static int slideFrom = -1;
  static int slideDir = 1;
  static uint32_t slideStartMs = 0;
  int cur = Nav::currentScreen();
  int screenCount = (int)Screens::count();
  if (cur != shownScreen) {
    if (!menuOpen && Net::isConnected() && shownScreen >= 0 && shownScreen < screenCount) {
      slideFrom = shownScreen;
      slideDir = ((cur - shownScreen + screenCount) % screenCount) * 2 <= screenCount ? 1 : -1;
      slideStartMs = millis();
    }
    shownScreen = cur;
  }
  float slideT = slideFrom >= 0 ? (float)(millis() - slideStartMs) / SCREEN_SLIDE_MS : 1.0f;
  if (menuOpen || slideT >= 1.0f || slideFrom >= screenCount) slideFrom = -1;

  display->fillScreen(0);
  if (menuOpen) Menu::draw(*display);
  else if (!Net::isConnected()) Net::draw(*display);
  else if (slideFrom >= 0) {
    float eased = 1.0f - (1.0f - slideT) * (1.0f - slideT);
    int travel = (int)((1.0f - eased) * PANEL_HEIGHT + 0.5f);  // vertical px still to go
    display->setShiftY(-slideDir * (PANEL_HEIGHT - travel));   // old screen leaving
    Screens::get(slideFrom)->draw(*display);
    display->setShiftY(slideDir * travel);                      // new screen arriving
    Screens::get(cur)->draw(*display);
    display->setShiftY(0);
  } else Screens::get(cur)->draw(*display);
  display->flipDMABuffer();

  measureRenderFps();
  // Hold a steady frame rate.
  static TickType_t lastWake = xTaskGetTickCount();
  vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(1000 / RENDER_FPS));
}
