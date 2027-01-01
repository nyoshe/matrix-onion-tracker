#include <initializer_list>
#include <utility>

#include "CandlestickScreen.h"

// The registry has 32 slots; Time + Change and Onion Status use two of them.
static_assert(MAX_TRACKED_COINS > 0 && MAX_TRACKED_COINS <= 30,
              "MAX_TRACKED_COINS must be between 1 and 30");

namespace {

template <size_t Slot>
struct CoinChartRegistration {
  CandlestickScreen screen;
  ScreenRegistrar registrar;

  CoinChartRegistration() : screen(Slot), registrar(&screen, 10 + Slot) {}

  static CoinChartRegistration instance;
};

template <size_t Slot>
CoinChartRegistration<Slot> CoinChartRegistration<Slot>::instance;

template <size_t... Slots>
bool registerCoinScreens(std::index_sequence<Slots...>) {
  // Force one static registration per slot.
  (void)std::initializer_list<int>{
      (CoinChartRegistration<Slots>::instance, 0)...};
  return true;
}

[[maybe_unused]] const bool coinScreensRegistered =
    registerCoinScreens(std::make_index_sequence<MAX_TRACKED_COINS>{});

}  // namespace
