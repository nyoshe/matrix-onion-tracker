#include "OnionStore.h"

#include <Arduino.h>
#include <freertos/idf_additions.h>
#include <Preferences.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
Preferences prefs;
SemaphoreHandle_t mutex;
OnionStore::Entry entries[MAX_ONION_LINKS];
int entryCount = 0;
char apiBaseStorage[OnionStore::kApiBaseLen] = "";

void copyTruncated(char* dst, size_t dstLen, const char* src) {
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

String hostFromUrl(const String& value) {
  int start = value.indexOf("://") + 3;
  int end = value.indexOf('/', start);
  if (end < 0) end = value.length();
  return value.substring(start, end);
}

bool normalizeUrl(const char* input, char* out, size_t outLen) {
  String value = input ? input : "";
  value.trim();
  if (!value.startsWith("http://") && !value.startsWith("https://")) {
    value = "http://" + value;
  }
  if (value.length() >= outLen) return false;
  for (const char* p = value.c_str(); *p; p++) {
    if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') return false;
  }

  int schemeEnd = value.indexOf("://");
  if (schemeEnd < 0) return false;
  int hostStart = schemeEnd + 3;
  int hostEnd = value.indexOf('/', hostStart);
  if (hostEnd < 0) hostEnd = value.length();
  String host = value.substring(hostStart, hostEnd);
  String lowerHost = host;
  lowerHost.toLowerCase();
  if (lowerHost.length() <= 6 || !lowerHost.endsWith(".onion")) return false;
  for (unsigned int i = 0; i < host.length(); i++) {
    unsigned char c = (unsigned char)host[i];
    if (!isalnum(c) && c != '-' && c != '.') return false;
  }

  copyTruncated(out, outLen, value.c_str());
  return true;
}

bool validApiBase(const char* base) {
  if (!base || !base[0]) return true;
  String value = base;
  if (value.length() >= OnionStore::kApiBaseLen) return false;
  if (!value.startsWith("http://") && !value.startsWith("https://")) return false;
  for (const char* p = value.c_str(); *p; p++) {
    if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') return false;
  }
  return true;
}

void save() {
  prefs.putInt("count", entryCount);
  prefs.putString("apiBase", apiBaseStorage);
  for (int i = 0; i < entryCount; i++) {
    char key[8];
    snprintf(key, sizeof(key), "l%d", i);
    prefs.putString(key, entries[i].label);
    snprintf(key, sizeof(key), "u%d", i);
    prefs.putString(key, entries[i].url);
  }
}
}  // namespace

void OnionStore::begin() {
  mutex = xSemaphoreCreateMutex();
  prefs.begin("onionstore", false);
  entryCount = prefs.getInt("count", 0);
  if (entryCount < 0) entryCount = 0;
  if (entryCount > MAX_ONION_LINKS) entryCount = MAX_ONION_LINKS;
  String savedBase = prefs.getString("apiBase", ONION_API_BASE);
  bool feedInitialized = prefs.getBool("onionFeedV2", false);
  if (savedBase.length() == 0) {
    savedBase = ONION_API_BASE;
  }
  if (savedBase == "https://lesskyc.com/q/status.json" && !feedInitialized) {
    savedBase = ONION_API_BASE;
  }
  if (savedBase == ONION_API_BASE) feedInitialized = true;
  prefs.putBool("onionFeedV2", feedInitialized);
  copyTruncated(apiBaseStorage, sizeof(apiBaseStorage), savedBase.c_str());
  prefs.putString("apiBase", apiBaseStorage);
  for (int i = 0; i < entryCount; i++) {
    char key[8];
    snprintf(key, sizeof(key), "l%d", i);
    copyTruncated(entries[i].label, sizeof(entries[i].label), prefs.getString(key, "").c_str());
    snprintf(key, sizeof(key), "u%d", i);
    copyTruncated(entries[i].url, sizeof(entries[i].url), prefs.getString(key, "").c_str());
  }
  Serial.printf("OnionStore: %d onion link(s), feed %s\n", entryCount, apiBaseStorage);
}

OnionStore::Snapshot OnionStore::snapshot() {
  xSemaphoreTake(mutex, portMAX_DELAY);
  Snapshot s;
  s.count = entryCount;
  memcpy(s.entries, entries, sizeof(entries));
  copyTruncated(s.apiBase, sizeof(s.apiBase), apiBaseStorage);
  xSemaphoreGive(mutex);
  return s;
}

int OnionStore::count() { return entryCount; }
const char* OnionStore::label(int i) {
  return (i >= 0 && i < entryCount) ? entries[i].label : "";
}
const char* OnionStore::url(int i) {
  return (i >= 0 && i < entryCount) ? entries[i].url : "";
}
const char* OnionStore::apiBase() { return apiBaseStorage; }

int OnionStore::add(const char* newLabel, const char* newUrl) {
  char normalized[OnionStore::kUrlLen];
  if (!normalizeUrl(newUrl, normalized, sizeof(normalized))) return -1;

  xSemaphoreTake(mutex, portMAX_DELAY);
  int slot = -1;
  for (int i = 0; i < entryCount; i++) {
    if (strcmp(entries[i].url, normalized) == 0) {
      slot = i;
      break;
    }
  }
  if (slot < 0) {
    if (entryCount >= MAX_ONION_LINKS) {
      xSemaphoreGive(mutex);
      return -1;
    }
    slot = entryCount++;
  }

  if (newLabel && newLabel[0]) {
    copyTruncated(entries[slot].label, sizeof(entries[slot].label), newLabel);
  } else {
    String host = hostFromUrl(String(normalized));
    copyTruncated(entries[slot].label, sizeof(entries[slot].label), host.c_str());
  }
  copyTruncated(entries[slot].url, sizeof(entries[slot].url), normalized);
  save();
  xSemaphoreGive(mutex);
  return slot;
}

bool OnionStore::remove(int i) {
  xSemaphoreTake(mutex, portMAX_DELAY);
  if (i < 0 || i >= entryCount) {
    xSemaphoreGive(mutex);
    return false;
  }
  for (int k = i; k < entryCount - 1; k++) entries[k] = entries[k + 1];
  entryCount--;
  save();
  xSemaphoreGive(mutex);
  return true;
}

bool OnionStore::setApiBase(const char* base) {
  if (!validApiBase(base)) return false;
  xSemaphoreTake(mutex, portMAX_DELAY);
  copyTruncated(apiBaseStorage, sizeof(apiBaseStorage), base ? base : "");
  prefs.putString("apiBase", apiBaseStorage);
  prefs.putBool("onionFeedV2", true);
  xSemaphoreGive(mutex);
  return true;
}
