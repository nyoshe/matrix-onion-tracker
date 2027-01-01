#pragma once

#include <stdint.h>

// Background polling of an external onion status feed (JSON or onion.live HTML).
// Each URL has a fixed-size rolling history; samples are -1 unknown, 0 down, or 1 up.
namespace OnionFeed {
void begin();  // call once from setup(), after OnionStore::begin()

constexpr int kHistoryCount = 64;

struct History {
  bool valid = false;
  int count = 0;
  float uptime = -1;  // percent, or -1 until data is available
  int8_t samples[kHistoryCount] = {};
};

History history(const char* url);
}  // namespace OnionFeed
