# matrix-onion-tracker

A crypto price + onion-link (.onion) availability board on an ELEGOO
ESP-WROOM-32 board, drawing on a Waveshare 64x32 RGB (HUB75) LED matrix.
Same hardware as [led-matrix-audio-visualizer](../led-matrix-audio-visualizer),
minus the SparkFun Sound Detector -- this one will poll prices and onion
uptime over WiFi instead of listening to a mic.

**Status: partial.** WiFi connects to a saved network automatically, or
starts an access point with a web config page to add one; that same page
also manages which coins and onion links to track. Each tracked coin gets a
real candlestick chart from CoinGecko, and each saved onion link gets an
uptime graph from a configurable checker API (see **Onion links** below).

## Build environment

```sh
nix develop          # or `direnv allow` to load it automatically
make setup           # first time only: installs the ESP32 core and libraries into .arduino/
make upload          # compile and flash to /dev/ttyUSB0 (override with PORT=/dev/ttyUSBx)
make monitor         # serial console at 115200 baud
```

The ESP32 toolchains that arduino-cli downloads are prebuilt binaries for a normal Linux layout, so the flake wraps `arduino-cli` in an FHS environment. Without it they won't run on NixOS.

The `Makefile`'s FQBN sets `PartitionScheme=huge_app`: a single 3 MB app partition instead of the default's two 1.25 MB OTA slots plus an unused 1.5 MB SPIFFS filesystem. This board is flashed over USB, not OTA, and `Preferences` (NVS) handles storage, not a filesystem, so neither of those is missed. If you ever do want OTA updates, switch back to a scheme with two app slots (e.g. `default`).

## Wiring

The pin map targets the **ELEGOO ESP-WROOM-32** dev board, which has the 38-pin ESP32-DevKitC layout. Each group of wires goes to a run of neighbouring header pins. The boot-strapping pins (0, 2, 12, 15) are left free so the board always boots and flashes cleanly. There's no microphone this time, so the audio input pin from the visualizer project (VP/36) is simply unused.

```
              antenna
          ┌─────────────┐
  3V3   ● │ ◄ ENC +     │ ●  GND   ◄ matrix GND, ENC GND
  EN    ● │             │ ●  23    ◄ A
  VP 36 ● │             │ ●  22    ◄ B
  VN 39 ● │ ◄ ENC SW    │ ●  TX
  34    ● │ ◄ ENC DT    │ ●  21    ◄ C
  35    ● │ ◄ ENC CLK   │ ●  19    ◄ D
  32    ● │ ◄ R1        │ ●  18    ◄ CLK
  33    ● │ ◄ B1        │ ●  5     ◄ LAT
  25    ● │ ◄ G1        │ ●  17    ◄ OE
  26    ● │ ◄ R2        │ ●  16
  27    ● │ ◄ B2        │ ●  4
  14    ● │ ◄ G2        │ ●  0
  12    ● │             │ ●  2
  GND   ● │             │ ●  15
  13    ● │             │ ●  SD1
  SD2   ● │             │ ●  SD0
  SD3   ● │             │ ●  CLK
  CMD   ● │             │
  5V    ● │             │
          └────[USB]────┘
```

| HUB75 (2×8 ribbon) | ESP32 | | HUB75 | ESP32 |
|---|---|---|---|---|
| R1 | 32 | | G1 | 25 |
| B1 | 33 | | GND | GND (top of right header) |
| R2 | 26 | | G2 | 14 |
| B2 | 27 | | E | — (not used at 32 rows) |
| A | 23 | | B | 22 |
| C | 21 | | D | 19 |
| CLK | 18 | | LAT | 5 |
| OE | 17 | | GND | GND (same pin is fine) |

The colour lines run down the left header and the address/control lines down the right header, in the same order as the HUB75 connector.

Wire **both** HUB75 GND pins. They can land on the same ESP32 GND pin, since all the ESP32's GND pins are one net. With only one ground wire, ground bounce corrupted bits whenever many data lines switched at once.

Power the matrix from its own 5 V supply rated for at least 2–4 A, and tie its GND to the ESP32's GND.

| KY-040 | ESP32 |
|---|---|
| SW | VN / 39 |
| CLK | 35 |
| DT | 34 |
| + | 3V3 |
| GND | GND |

SW, CLK and DT land on three consecutive rows of the left header (VN, 34, 35), so all three wires come off together. All three are input-only ADC1 pins with no internal pull resistor, so they rely on the KY-040 module's own onboard pull-ups (standard on these breakout boards).

## Screens

| # | Name | What it shows |
|---|---|---|
| 0.. | *(coin)* Chart | One per tracked coin (up to `MAX_TRACKED_COINS`, 6 by default). Full-page candlestick chart (last ~24h, bucketed to 64 1px candles with no gap between them) with symbol/price/24h change scrolling on top. Bitcoin and Monero are tracked by default; add/remove coins from the config page |
| *before last* | Time + Change | Current time (NTP-synced via `src/core/Clock`; timezone selectable in the menu's **Timezone** item, Eastern/NC by default) plus each tracked coin's 24h % change, green up / red down. Rows scroll vertically when there are more coins than fit; `--:--` until NTP syncs |
| *last* | Onion Overview | One scrolling list of all saved onion links (up to `MAX_ONION_LINKS`, 4 by default), with no separate per-link screens. Each link occupies one line with its label and latest `UP`, `DOWN`, or `--` status; long labels scroll horizontally and the list scrolls vertically when needed. Add/remove links and configure the checker API on the config page |

A QR code for the config page, its URL as text, and the currently joined network live under the menu's **Network** item instead of in this rotation -- see **Menu** below.

**Tracked coins:** managed from the config page (see **WiFi** below), backed by `src/core/CoinStore` (NVS). Each entry is a [CoinGecko](https://www.coingecko.com) id (the slug in a coin's `coingecko.com/en/coins/<id>` URL, e.g. `ethereum`) plus a short display symbol; leaving the symbol blank uppercases the id instead. A chart slot that has no coin in it (list shorter than `MAX_TRACKED_COINS`) just doesn't appear in the rotation. An id CoinGecko doesn't recognize (typo) shows a warning next to it on the config page instead of silently breaking the others' updates.

**Prices and charts:** `src/core/PriceFeed` polls [CoinGecko's keyless public API](https://docs.coingecko.com/docs/keyless-public-api) on a background task pinned to core 0, so the blocking HTTPS requests never stall rendering on core 1 -- live price + 24h change every `PRICE_POLL_INTERVAL_MS` (60 s by default, one combined call covering every tracked coin), OHLC chart history every `PRICE_HISTORY_POLL_INTERVAL_MS` per coin (5 min by default), round-robining one coin's history request at a time rather than firing one per coin back to back. All CoinGecko calls (price and history) are serialized at least `PRICE_MIN_CALL_GAP_MS` apart, and a failed fetch retries after `PRICE_RETRY_DELAY_MS` (15 s) rather than waiting the full interval -- all in `src/config.h`, sized around that tier's shared ~5 requests/min per IP. CoinGecko's attribution requirement applies if you show this data publicly. The HTTPS client skips certificate validation (`setInsecure()`) rather than pinning a root CA that would need updating whenever CoinGecko rotates its cert chain -- the data is public and read-only, so that only risks a spoofed price, not a credential leak.

Each candle is 1px wide with no gap to the next (`PriceFeed::kCandleCount`, `src/core/PriceFeed.h`, matches the panel's 64px width); the high-low shadow draws at quarter brightness under the full-brightness open-close body, and the price is yellow (the symbol and % change stay white/green/red). CoinGecko's keyless tier only ever returns ~48-50 raw 30min candles for a day, so the thinnest ~16 of the 64 repeat their nearest raw candle rather than showing unique data -- there's no keyless endpoint with finer granularity to fill that in for real.

**Onion links:** managed on the config page's **Onions** tab and persisted by `src/core/OnionStore` (NVS). For a hosted setup with no local checker, the default is `https://onion.live`. `src/core/OnionFeed` uses onion.live's `/verify?link=...` lookup to find the listed site's `/status/<site>` page, matches the saved onion hostname in that page's address rows, and reads its Up/Down state. It polls onion.live every 5 min but appends one local sample every 30 min, so fetches don't inflate the graph. Only sites listed by onion.live are supported; unlisted or retired addresses remain waiting for data. The previous LessKYC default is migrated to onion.live once; LessKYC remains supported by setting **Checker API** to `https://lesskyc.com/q/status.json`. LessKYC's top-level `services` array is matched by onion hostname, and one local sample is appended whenever `last_checked` changes; repeated fetches of an unchanged check are not counted twice. The firmware retains 64 samples per URL and calculates cumulative uptime while the ESP32 is active. Other JSON APIs can still be used: the API base is appended with `?url=<URL-encoded onion URL>` (or `&url=` when it already has a query string), and may return `up` or `status` (`up`/`online`), optional `uptime`/`uptime_30d`, and optional `history` as an array of 0/1 samples. Without `history`, the firmware adds each result to its own rolling history. Poll/retry timing and the default link cap are in `src/config.h`; the optional self-hosted checker is described below.
**Switching:** turn the KY-040 to move directly through the screens; press the board's **BOOT** button to go to the next one. Over serial (`make monitor`), send `n` for next, `p` for previous, `l` to list them, or `0`–`9` to pick one. Send `d` to print the measured render frame rate. To rotate through them automatically, set `AUTO_CYCLE_MS` in `src/config.h`.

## Menu (KY-040)

While a screen is showing, turning the encoder switches directly between screens. Press it to open a small menu instead: **Screen**, **Brightness**, **Timezone**, **Font**, **Network**, **Back** (the list scrolls once it outgrows the panel). Turn to move the highlight, press to open that item. **Screen** opens a scrolling list of registered screens: turn to change the active screen and press to confirm and return to the list. **Brightness** and **Timezone** are editable values -- turn to change, press again to confirm and return to the list. **Timezone** cycles POSIX timezone rules (UTC, US Eastern/Central/Mountain/Pacific with DST, Central EU), persisted in NVS and applied to the Time + Change screen immediately (`src/core/Clock.cpp`). **Font** opens a submenu (**Clock**, **Graph**, **Menu**, **Onion**, **Back**; press **Back** to return one level) where each entry is an editable value that picks the font for the Time + Change coin rows, the coin chart headers, the menu itself and the onion graph headers (Tom Thumb, Picopixel, Org 01, Tiny 3x3, built-in 5x7, all 5x7 or smaller), with a live preview while editing; each is persisted in NVS and layouts follow the font's height (`src/core/Fonts.cpp`, the list at the top of that file is where to add more). **Network** is a view, not a value: it shows a QR code for the config page's current URL (`Net::configUrl()`), the URL as scrolling text, and whichever network reaches it -- the AP's SSID before a network is joined, the joined network's name after. Turning does nothing there; press to return to the list. Selecting **Back** (or pressing while it's highlighted) closes the menu and returns to the active screen. State lives in `src/core/Menu.cpp`; the Network view's drawing is in `src/core/NetworkView.cpp` (not a `Screen`, so it still works before any screen is dispatched -- see **WiFi** below); the encoder itself is read in `src/core/Encoder.cpp`.

Without an encoder in hand, drive it over serial (`make monitor`): `<`/`>` turn, `c` clicks.

## WiFi

At boot, each saved network (`src/core/NetworkStore`) is tried in turn (`WIFI_PER_NETWORK_TIMEOUT_MS` each, see `src/config.h`), and the panel shows **Connecting...** plus which network it's currently trying. If one connects, that's it -- the board is on your network, and the panel moves on to its normal screens. If none do, or none are saved, it starts an access point instead and the panel shows that state persistently (not just at boot) until a network connects:

- **SSID:** `WIFI_AP_SSID` in `src/config.h` (`config` by default)
- **Password:** none -- it's an open network, for easy access during setup
- **Config page:** connect to that AP and visit `http://192.168.4.1` (shown on the panel too)

The panel's AP-mode screen is drawn in `Net::draw()` (`src/core/Net.cpp`); if `WIFI_AP_SSID` is long, it can run past the panel's 64px width at the current font, since it's static text rather than a scrolling ticker. The menu's **Network** item (see **Menu** above) works in AP mode and once connected, since the menu draws over whatever `loop()` would otherwise show; that makes it the easiest way to get the config page's URL onto a phone via its QR code. During the first connect attempts at boot, before the AP comes up, it just shows **Connecting...** with no QR code yet, same as `Net::draw()`.

While the AP is active, `ConfigPortal` also runs a captive-portal DNS server (resolves every hostname to itself) and redirects every unmatched HTTP path to the config page. That's what makes phones and laptops pop a "sign in to network" prompt straight to it on their own, the same way hotel/airport WiFi does, instead of silently refusing to use a network with no real internet. It only covers plain HTTP connectivity checks -- a device whose check happens to go over HTTPS won't be fooled, so the prompt isn't guaranteed on every OS/version, but joining the AP and opening a browser to `192.168.4.1` always works as the fallback.

The page lists saved networks with a **Delete** button each, and a form to add one by SSID and password. Adding a network saves it and immediately tries connecting to it, while keeping the access point up (dual AP+STA mode) so the page stays reachable if it fails. On success, the access point drops and the page is reachable at the new network's IP instead (printed over serial, and shown on the panel via the menu's **Network** item).

The same page also lists tracked coins and saved onion links with add/delete forms, plus a checker API base URL setting -- see **Tracked coins** and **Onion links** above.

## Project layout

```
matrix-onion-tracker/
├── matrix-onion-tracker.ino              render loop: draw active screen or menu, button/serial/encoder input
└── src/
    ├── config.h                          pins, panel size, switching settings, timings
    ├── core/
    │   ├── Matrix.{h,cpp}                 HUB75 panel setup, runtime brightness
    │   ├── Color.h                        rgb565 / levelColor / hueColor helpers
    │   ├── Screen.h                       base class + REGISTER_SCREEN
    │   ├── Registry.cpp                   list of registered screens
    │   ├── Nav.{h,cpp}                    which screen is active (shared by sketch + menu)
    │   ├── Encoder.{h,cpp}                KY-040 quadrature + button reading
    │   ├── Menu.{h,cpp}                   on-screen menu state machine + drawing
    │   ├── NetworkView.{h,cpp}             menu's "Network" item: QR code + link text for the config page, and the joined network
    │   ├── NetworkStore.{h,cpp}           persisted list of saved WiFi networks (NVS)
    │   ├── Net.{h,cpp}                    tries saved networks, falls back to an AP
    │   ├── CoinStore.{h,cpp}              persisted list of tracked coins (NVS)
    │   ├── ConfigPortal.{h,cpp}           web page to add/remove networks/coins + captive-portal DNS/redirect
    │   ├── Http.{h,cpp}                  serialized HTTP text/JSON requests for the onion feed
    │   ├── OnionStore.{h,cpp}            persisted onion labels, URLs and API base (NVS)
    │   ├── OnionFeed.{h,cpp}             background polling and 64-sample uptime history
    │   ├── PriceFeed.{h,cpp}              polls CoinGecko for each tracked coin's price + OHLC on a background task
    │   ├── Clock.{h,cpp}                  SNTP time sync + selectable timezone (NVS-persisted)
    │   ├── Fonts.{h,cpp}                  selectable coin-row font (NVS-persisted)
    │   └── QrEncode.{h,c}                 vendored QR encoder (ricmoo/qrcode) -- the esp32 core ships its own qrcode.h on the same include path, so a library install of it would silently lose that name clash
    └── screens/                           one file per screen
        ├── CandlestickScreen.{h,cpp}       chart+overlay draw logic for one CoinStore slot
        ├── CoinChart.cpp                   registers MAX_TRACKED_COINS chart slots
        ├── TimeCoins.cpp                  clock + per-coin 24h change rows, scrolls when crowded
        └── OnionStatus.cpp                 registers one uptime graph per saved onion link
```

## Editor / LSP setup

arduino-cli's own `build/compile_commands.json` indexes its preprocessed `build/sketch/` copies, so clangd can't match real sources and misparses the whole tree. Run `make compile-db` after building: `tools/gen-compile-db.py` rewrites the database onto the real files and adds the flags host clang needs for ESP32 headers (`-m32`, `-D__XTENSA__`, `-nostdinc`, toolchain includes). Two host-side quirks it works around: Nix's clangd wrapper injects glibc/gcc include paths even under `-nostdinc` (under `-m32` that dies on the absent `gnu/stubs-32.h`; `tools/lsp-shim/` shadows it), and the Xtensa-only flags (`-mlongcalls` & co.) are dropped. The generated `compile_commands.json` is gitignored.

## Onion checker

The ESP32 cannot speak the Tor protocol itself, so point the firmware at an
external JSON API or run the included checker on a host that can reach Tor.
With Tor's SOCKS proxy listening on `127.0.0.1:9050`, run:

```sh
cd onion-checker
uv run --with 'requests[socks]' onion_checker.py
```

Then set the config page's **Checker API** base to
`http://<checker-host>:8080/check`. `TOR_SOCKS_HOST`, `TOR_SOCKS_PORT`,
`CHECKER_HOST`, `CHECKER_PORT`, and `CHECK_TIMEOUT_SECONDS` customize the
checker. It returns `up`, `status`, `http_code`, `uptime`, and `history`;
any HTTP response counts as reachable, while connection/Tor errors count as
down. The firmware currently disables HTTPS certificate verification for
external APIs, so use a trusted network or add certificate pinning/CA handling
before exposing it to an untrusted network.

## Adding a screen

Create one file in `src/screens/`. Nothing else needs editing, because the file registers itself:

```cpp
// src/screens/Hello.cpp
#include "../core/Screen.h"

class Hello : public Screen {
 public:
  const char* name() const override { return "Hello"; }

  void draw(Display& display) override {
    display.setCursor(2, 2);
    display.setTextColor(0xFFFF);
    display.print("hi");
  }
};

REGISTER_SCREEN(Hello, 30);  // the number sets its position in the rotation
```

The screen is cleared before `draw()` and shown afterwards. Draw the whole picture every frame and keep any history (scroll position, etc.) in member variables. Reset that history in `reset()`, which runs whenever the screen is selected. `Display` is an Adafruit_GFX, so lines, circles, rectangles and text all work.

## Tuning

- **Panel stays dark or shows garbage:** some Waveshare panels use an FM6126A driver. Uncomment `cfg.driver = HUB75_I2S_CFG::FM6126A;` in `src/core/Matrix.cpp`.
- **Pixels shimmer or show the wrong colour in fixed spots:** `cfg.clkphase` in `src/core/Matrix.cpp` is set to `false` because this panel misread R/B bits on the default edge (white showed as green). If a different panel misbehaves, try setting it back to `true`. The clock is already at the library's minimum of 8 MHz.
- **One colour consistently renders as another (not just in fixed spots):** that's a wiring crossover, not a timing issue -- swap the affected pins' values in `Pins` (`src/config.h`). `G1`/`B1` and `G2`/`B2` are already swapped from the panel's physical 33/25 and 27/14 order here, since green was rendering as blue on this board.
- **Brightness:** change `PANEL_BRIGHTNESS` in `src/config.h` (startup default) or use the menu's **Brightness** item at runtime.
- **Encoder turns the wrong way:** swap `ENCODER_CLK`/`ENCODER_DT` in `src/config.h`.
- **Encoder skips or double-counts steps:** `src/core/Encoder.cpp` decodes CLK/DT with a quadrature state machine (interrupts on both pins, no time-based debounce -- skipping an edge to "debounce" it would desync the table from the pins' real state). If it still misbehaves, it's more likely a wiring/contact issue than a timing one.
- **Button is flaky, especially once WiFi is in use:** GPIO39 (the `SW` pin) gets brief spurious pull-downs from the radio's ADC; `Encoder::pollButton()` requires two consecutive polls to agree before trusting a level change. Loosen or tighten that in `src/core/Encoder.cpp` if presses feel laggy or still bounce.
