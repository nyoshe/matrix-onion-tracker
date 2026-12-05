#include "Clock.h"

#include <Arduino.h>
#include <Preferences.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

namespace {

struct Zone {
  const char* label;  // menu value
  const char* posix;  // TZ env string; DST rules where applicable
  const char* tag;    // short screen-header tag
};

constexpr Zone kZones[] = {
    {"UTC", "UTC0", "UTC"},
    {"Eastern (NC)", "EST5EDT,M3.2.0/2,M11.1.0/2", "ET"},
    {"Central", "CST6CDT,M3.2.0/2,M11.1.0/2", "CT"},
    {"Mountain", "MST7MDT,M3.2.0/2,M11.1.0/2", "MT"},
    {"Pacific", "PST8PDT,M3.2.0/2,M11.1.0/2", "PT"},
    {"Central EU", "CET-1CEST,M3.5.0,M10.5.0/3", "CET"},
};
constexpr int kZoneCount = sizeof(kZones) / sizeof(kZones[0]);
constexpr int kDefaultZone = 1;  // Eastern: this board's home timezone

Preferences prefs;
int currentZone = kDefaultZone;

void applyZone() {
  setenv("TZ", kZones[currentZone].posix, 1);
  tzset();
}

}  // namespace

void Clock::begin() {
  prefs.begin("clock", false);
  currentZone = prefs.getInt("zone", kDefaultZone);
  if (currentZone < 0 || currentZone >= kZoneCount) currentZone = kDefaultZone;
  applyZone();
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
}

int Clock::zoneCount() { return kZoneCount; }

const char* Clock::zoneLabel(int i) { return kZones[i].label; }

const char* Clock::zoneTag(int i) { return kZones[i].tag; }

int Clock::zoneIndex() { return currentZone; }

void Clock::setZoneIndex(int i) {
  if (i < 0 || i >= kZoneCount || i == currentZone) return;
  currentZone = i;
  prefs.putInt("zone", i);
  applyZone();
}

bool Clock::synced() { return time(nullptr) >= 1000000000; }

void Clock::timeText(char* buf, size_t len) {
  if (!synced()) {
    snprintf(buf, len, "--:--");
    return;
  }
  time_t now = time(nullptr);
  struct tm tmNow;
  localtime_r(&now, &tmNow);
  strftime(buf, len, "%H:%M", &tmNow);
}


void Clock::dayText(char* buf, size_t len) {
  if (!synced()) {
    snprintf(buf, len, "---");
    return;
  }
  time_t now = time(nullptr);
  struct tm tmNow;
  localtime_r(&now, &tmNow);
  strftime(buf, len, "%a", &tmNow);
  for (char* c = buf; *c; c++) {
    if (*c >= 'a' && *c <= 'z') *c -= 'a' - 'A';
  }
}

void Clock::dateText(char* buf, size_t len) {
  if (!synced()) {
    snprintf(buf, len, "--/--");
    return;
  }
  time_t now = time(nullptr);
  struct tm tmNow;
  localtime_r(&now, &tmNow);
  strftime(buf, len, "%m/%d", &tmNow);
}
