#pragma once

#include <stddef.h>

// Time for the Time+Change screen: SNTP sync plus a selectable timezone
// (POSIX TZ strings, so DST rules like the US ones work), persisted in NVS.
namespace Clock {
void begin();  // call once from setup(), after Net::begin()

int zoneCount();
const char* zoneLabel(int i);  // menu value, e.g. "Eastern (NC)"
const char* zoneTag(int i);    // short screen-header tag, e.g. "ET"
int zoneIndex();
void setZoneIndex(int i);  // persists and applies immediately

bool synced();
void timeText(char* buf, size_t len);  // "HH:MM" in the selected zone, "--:--" until synced
void dayText(char* buf, size_t len);   // "SAT", "---" until synced
void dateText(char* buf, size_t len);  // "MM/DD", "--/--" until synced
}  // namespace Clock

