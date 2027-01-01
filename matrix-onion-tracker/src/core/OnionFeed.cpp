#include "OnionFeed.h"

#include <Arduino.h>
#include <freertos/idf_additions.h>
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>

#include "../config.h"
#include "Http.h"
#include "Net.h"
#include "OnionStore.h"

namespace {
struct Entry {
  char url[OnionStore::kUrlLen] = "";
  OnionFeed::History history;
  char lastChecked[40] = "";  // remote check timestamp; prevents duplicate samples
  char statusSlug[64] = "";   // onion.live status page slug; core0-only
  uint32_t lastSampleMs = 0;  // onion.live local sample schedule; core0-only
  uint32_t nextPollMs = 0;  // core0-only
};

SemaphoreHandle_t mutex;
Entry entries[MAX_ONION_LINKS];
int entryCount = 0;

void syncEntries() {
  OnionStore::Snapshot snap = OnionStore::snapshot();
  static Entry fresh[MAX_ONION_LINKS];
  for (int i = 0; i < snap.count; i++) {
    int old = -1;
    for (int j = 0; j < entryCount; j++) {
      if (strcmp(entries[j].url, snap.entries[i].url) == 0) {
        old = j;
        break;
      }
    }
    if (old >= 0) {
      fresh[i] = entries[old];
    } else {
      fresh[i] = Entry{};
      strncpy(fresh[i].url, snap.entries[i].url, sizeof(fresh[i].url) - 1);
    }
  }

  xSemaphoreTake(mutex, portMAX_DELAY);
  entryCount = snap.count;
  memcpy(entries, fresh, sizeof(entries));
  xSemaphoreGive(mutex);
}

String urlEncode(const char* value) {
  const char* hex = "0123456789ABCDEF";
  String out;
  for (const char* p = value; *p; p++) {
    unsigned char c = (unsigned char)*p;
    bool safe = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
    if (safe) {
      out += (char)c;
    } else {
      char encoded[4];
      snprintf(encoded, sizeof(encoded), "%%%02X", c);
      out += encoded;
    }
  }
  return out;
}

String urlHost(const char* value) {
  String url(value ? value : "");
  int scheme = url.indexOf("://");
  int start = scheme >= 0 ? scheme + 3 : 0;
  int end = url.indexOf('/', start);
  if (end < 0) end = url.length();
  String host = url.substring(start, end);
  int port = host.indexOf(':');
  if (port >= 0) host.remove(port);
  host.toLowerCase();
  return host;
}

bool sameOnionHost(const char* a, const char* b) {
  String ah = urlHost(a);
  String bh = urlHost(b);
  return ah.length() > 6 && ah.endsWith(".onion") && ah == bh;
}

bool lessKycFeed(const String& base) {
  String host = urlHost(base.c_str());
  return host == "lesskyc.com" || host == "www.lesskyc.com";
}

bool onionLiveFeed(const String& base) {
  String host = urlHost(base.c_str());
  return host == "onion.live" || host == "www.onion.live";
}

String onionLiveOrigin(const String& base) {
  int scheme = base.indexOf("://");
  int start = scheme >= 0 ? scheme + 3 : 0;
  int end = base.indexOf('/', start);
  if (end < 0) end = base.length();
  return base.substring(0, end);
}

char lowerChar(char c) {
  return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

bool spaceChar(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

const char* onionHostBegin(const char* url) {
  const char* scheme = strstr(url, "://");
  return scheme ? scheme + 3 : url;
}

const char* onionHostEnd(const char* begin) {
  const char* end = begin;
  while (*end && *end != '/' && *end != ':' && *end != '?' && *end != '#') ++end;
  return end;
}

const char* onionHostBeginBytes(const char* url, size_t len) {
  for (size_t i = 0; i + 2 < len; i++) {
    if (url[i] == ':' && url[i + 1] == '/' && url[i + 2] == '/') return url + i + 3;
  }
  return url;
}

const char* onionHostEndBytes(const char* begin, const char* limit) {
  const char* end = begin;
  while (end < limit && *end != '/' && *end != ':' && *end != '?' && *end != '#') ++end;
  return end;
}

bool sameOnionHostBytes(const char* savedUrl, const char* remote, size_t remoteLen) {
  const char* savedBegin = onionHostBegin(savedUrl);
  const char* savedEnd = onionHostEnd(savedBegin);
  const char* remoteBegin = onionHostBeginBytes(remote, remoteLen);
  const char* remoteEnd = onionHostEndBytes(remoteBegin, remote + remoteLen);
  size_t savedLen = (size_t)(savedEnd - savedBegin);
  size_t remoteHostLen = (size_t)(remoteEnd - remoteBegin);
  if (savedLen != remoteHostLen || remoteHostLen <= 6) return false;
  for (size_t i = 0; i < remoteHostLen; i++) {
    if (lowerChar(savedBegin[i]) != lowerChar(remoteBegin[i])) return false;
  }
  const char* suffix = ".onion";
  for (size_t i = 0; i < 6; i++) {
    if (lowerChar(remoteEnd[-6 + i]) != suffix[i]) return false;
  }
  return true;
}

bool onionLiveStatusSlug(const char* html, char* slug, size_t len) {
  if (!html || len == 0) return false;
  const char* marker = strstr(html, "Full status of");
  if (!marker) return false;

  const char* path = nullptr;
  const char* cursor = html;
  while (cursor < marker) {
    const char* found = strstr(cursor, "/status/");
    if (!found || found >= marker) break;
    path = found;
    cursor = found + 1;
  }
  if (!path) return false;

  const char* start = path + 8;
  const char* doubleEnd = strchr(start, '"');
  const char* singleEnd = strchr(start, '\'');
  const char* end = doubleEnd;
  if (!end || (singleEnd && singleEnd < end)) end = singleEnd;
  if (!end || end > marker || end == start) return false;
  size_t valueLen = (size_t)(end - start);
  if (valueLen >= len) return false;
  memcpy(slug, start, valueLen);
  slug[valueLen] = '\0';
  return true;
}

bool onionLiveStatus(const char* html, const char* savedUrl, bool& up) {
  const char* pos = html;
  while ((pos = strstr(pos, "class=\"st-addr\"")) != nullptr) {
    const char* valueStart = strchr(pos, '>');
    if (!valueStart) return false;
    ++valueStart;
    const char* valueEnd = strstr(valueStart, "</span>");
    if (!valueEnd) return false;
    const char* next = valueEnd;

    while (valueStart < valueEnd && spaceChar(*valueStart)) ++valueStart;
    while (valueEnd > valueStart && spaceChar(valueEnd[-1])) --valueEnd;
    if (sameOnionHostBytes(savedUrl, valueStart, (size_t)(valueEnd - valueStart))) {
      const char* rowEnd = strstr(valueEnd, "</tr>");
      const char* pill = strstr(valueEnd, "class=\"st-pill");
      if (!rowEnd || !pill || pill > rowEnd) return false;
      const char* textStart = strchr(pill, '>');
      if (!textStart) return false;
      ++textStart;
      const char* textEnd = strstr(textStart, "</span>");
      if (!textEnd || textEnd > rowEnd) return false;
      while (textStart < textEnd && spaceChar(*textStart)) ++textStart;
      while (textEnd > textStart && spaceChar(textEnd[-1])) --textEnd;
      size_t statusLen = (size_t)(textEnd - textStart);
      if (statusLen == 2 && lowerChar(textStart[0]) == 'u' && lowerChar(textStart[1]) == 'p') {
        up = true;
        return true;
      }
      if (statusLen == 4 && lowerChar(textStart[0]) == 'd' && lowerChar(textStart[1]) == 'o' &&
          lowerChar(textStart[2]) == 'w' && lowerChar(textStart[3]) == 'n') {
        up = false;
        return true;
      }
      return false;
    }
    pos = next;
  }
  return false;
}

class LiveWindow {
 public:
  LiveWindow(bool verify, const char* savedUrl, char* slug, size_t slugLen, bool& up)
      : verify_(verify), savedUrl_(savedUrl), slug_(slug), slugLen_(slugLen), up_(up) {}

  bool feed(const uint8_t* data, size_t size) {
    if (found_) return true;
    received_ += size;
    while (size) {
      if (windowLen_ == kWindowLimit - 1) {
        memmove(window_, window_ + windowLen_ - kWindowKeep, kWindowKeep);
        windowLen_ = kWindowKeep;
      }
      size_t available = kWindowLimit - 1 - windowLen_;
      size_t n = size < available ? size : available;
      memcpy(window_ + windowLen_, data, n);
      windowLen_ += n;
      data += n;
      size -= n;
      window_[windowLen_] = '\0';
      if (verify_) {
        found_ = onionLiveStatusSlug(window_, slug_, slugLen_);
      } else {
        found_ = onionLiveStatus(window_, savedUrl_, up_);
      }
      if (found_) return true;
    }
    return true;
  }

  bool found() const { return found_; }
  size_t received() const { return received_; }

 private:
  enum { kWindowLimit = 4096, kWindowKeep = 2048 };
  bool verify_;
  const char* savedUrl_;
  char* slug_;
  size_t slugLen_;
  bool& up_;
  char window_[kWindowLimit] = {};
  size_t windowLen_ = 0;
  bool found_ = false;
  size_t received_ = 0;
};

bool liveWindowFeed(const uint8_t* data, size_t size, void* context) {
  return static_cast<LiveWindow*>(context)->feed(data, size);
}




void recalculate(OnionFeed::History& h) {
  int up = 0;
  for (int i = 0; i < h.count; i++) up += h.samples[i] == 1;
  h.uptime = h.count ? 100.0f * up / h.count : -1;
  h.valid = h.count > 0;
}

void appendSample(OnionFeed::History& h, int8_t sample) {
  if (h.count < OnionFeed::kHistoryCount) {
    h.samples[h.count++] = sample;
  } else {
    memmove(h.samples, h.samples + 1, sizeof(h.samples) - sizeof(h.samples[0]));
    h.samples[OnionFeed::kHistoryCount - 1] = sample;
  }
}

bool fetchFeed(const String& base) {
  JsonDocument doc;
  if (!Http::getJson(base, doc)) return false;

  JsonArray services = doc["services"];
  if (services.isNull()) {
    Serial.println("OnionFeed: expected a services array");
    return false;
  }
  const char* generatedAt = doc["generated_at"] | "";
  int updated = 0;

  for (JsonObject service : services) {
    const char* remoteUrl = service["url"] | "";
    if (!remoteUrl[0]) continue;

    int match = -1;
    for (int i = 0; i < entryCount; i++) {
      if (sameOnionHost(entries[i].url, remoteUrl)) {
        match = i;
        break;
      }
    }
    if (match < 0) continue;

    const char* status = service["status"] | "";
    bool up;
    if (strcmp(status, "up") == 0 || strcmp(status, "online") == 0) {
      up = true;
    } else if (strcmp(status, "down") == 0 || strcmp(status, "offline") == 0) {
      up = false;
    } else {
      continue;
    }

    const char* checked = service["last_checked"] | "";
    if (!checked[0]) checked = generatedAt;
    if (!checked[0]) continue;

    xSemaphoreTake(mutex, portMAX_DELAY);
    Entry& entry = entries[match];
    if (strcmp(entry.lastChecked, checked) != 0) {
      OnionFeed::History h = entry.history;
      appendSample(h, up ? 1 : 0);
      recalculate(h);
      entry.history = h;
      strncpy(entry.lastChecked, checked, sizeof(entry.lastChecked) - 1);
      entry.lastChecked[sizeof(entry.lastChecked) - 1] = '\0';
      updated++;
    }
    xSemaphoreGive(mutex);
  }

  Serial.printf("OnionFeed: LessKYC updated %d link(s)\n", updated);
  return true;
}


bool fetchOne(int i, const String& base) {
  String url = base;
  if (base.endsWith("?") || base.endsWith("&")) {
    url += "url=";
  } else {
    url += base.indexOf('?') >= 0 ? "&url=" : "?url=";
  }
  url += urlEncode(entries[i].url);

  JsonDocument doc;
  if (!Http::getJson(url, doc)) return false;

  bool up = false;
  JsonVariant upValue = doc["up"];
  if (!upValue.isNull()) {
    up = upValue.as<bool>();
  } else {
    const char* status = doc["status"] | "";
    if (!status[0]) return false;
    up = strcmp(status, "up") == 0 || strcmp(status, "online") == 0;
  }

  float reportedUptime = -1;
  if (!doc["uptime"].isNull()) {
    reportedUptime = doc["uptime"].as<float>();
  } else if (!doc["uptime_30d"].isNull()) {
    reportedUptime = doc["uptime_30d"].as<float>();
  }

  JsonArray raw = doc["history"];
  OnionFeed::History h;
  if (!raw.isNull() && raw.size() > 0) {
    int n = raw.size();
    int start = n > OnionFeed::kHistoryCount ? n - OnionFeed::kHistoryCount : 0;
    for (int j = start; j < n; j++) {
      h.samples[h.count++] = raw[j].as<int>() ? 1 : 0;
    }
  } else {
    xSemaphoreTake(mutex, portMAX_DELAY);
    h = entries[i].history;
    appendSample(h, up ? 1 : 0);
    recalculate(h);
    if (reportedUptime >= 0) h.uptime = reportedUptime;
    entries[i].history = h;
    xSemaphoreGive(mutex);
    return true;
  }

  recalculate(h);
  if (reportedUptime >= 0) h.uptime = reportedUptime;
  xSemaphoreTake(mutex, portMAX_DELAY);
  entries[i].history = h;
  xSemaphoreGive(mutex);
  return true;
}

bool fetchOnionLiveOne(int i, const String& base) {
  String origin = onionLiveOrigin(base);
  bool up = false;
  if (!entries[i].statusSlug[0]) {
    LiveWindow parser(true, entries[i].url, entries[i].statusSlug,
                      sizeof(entries[i].statusSlug), up);
    if (!Http::getText(origin + "/verify?link=" + urlEncode(entries[i].url),
                       liveWindowFeed, &parser)) return false;
    Serial.printf("OnionFeed: verify stream %u bytes, found %d\n",
                  (unsigned)parser.received(), parser.found() ? 1 : 0);
    if (!parser.found()) {
      Serial.printf("OnionFeed: onion.live has no listed status for %s\n", entries[i].url);
      return false;
    }
  }

  LiveWindow parser(false, entries[i].url, nullptr, 0, up);
  if (!Http::getText(origin + "/status/" + entries[i].statusSlug,
                     liveWindowFeed, &parser)) {
    entries[i].statusSlug[0] = '\0';
    return false;
  }
  Serial.printf("OnionFeed: status stream %u bytes, found %d\n",
                (unsigned)parser.received(), parser.found() ? 1 : 0);
  if (!parser.found()) {
    Serial.printf("OnionFeed: onion.live address not found or unknown: %s\n", entries[i].url);
    return false;
  }
  Serial.printf("OnionFeed: onion.live %s -> %s\n", entries[i].url, up ? "up" : "down");

  uint32_t now = millis();
  xSemaphoreTake(mutex, portMAX_DELAY);
  Entry& entry = entries[i];
  if (entry.history.count == 0 ||
      now - entry.lastSampleMs >= ONION_LIVE_SAMPLE_INTERVAL_MS) {
    OnionFeed::History h = entry.history;
    appendSample(h, up ? 1 : 0);
    recalculate(h);
    entry.history = h;
    entry.lastSampleMs = now;
  }
  xSemaphoreGive(mutex);
  return true;
}


void taskFn(void*) {
  uint32_t nextCallMs = 0;
  uint32_t nextFeedMs = 0;
  int turn = 0;
  for (;;) {
    syncEntries();
    uint32_t now = millis();
    String base = OnionStore::snapshot().apiBase;
    static uint32_t nextStatusMs = 0;
    if (now >= nextStatusMs) {
      Serial.printf("OnionFeed: links=%d connected=%d base=%s\n", entryCount, Net::isConnected() ? 1 : 0, base.c_str());
      nextStatusMs = now + 10000;
    }
    if (Net::isConnected() && entryCount > 0 && base.length() > 0) {
      if (lessKycFeed(base)) {
        // LessKYC returns one services array for all links. Fetch it once,
        // then use last_checked to avoid counting the same check repeatedly.
        if (now >= nextFeedMs) {
          bool ok = fetchFeed(base);
          uint32_t delay = ok ? ONION_POLL_INTERVAL_MS : ONION_RETRY_DELAY_MS;
          nextFeedMs = now + delay;
          nextCallMs = now + ONION_MIN_CALL_GAP_MS;
        }
      } else if (now >= nextCallMs) {
        turn %= entryCount;
        int i = turn++;
        if (now >= entries[i].nextPollMs) {
          bool live = onionLiveFeed(base);
          Serial.printf("OnionFeed: fetching %s for %s\n", live ? "onion.live" : "JSON", entries[i].url);
          bool ok = live ? fetchOnionLiveOne(i, base) : fetchOne(i, base);
          uint32_t delay = !ok ? ONION_RETRY_DELAY_MS
                               : live ? ONION_LIVE_POLL_INTERVAL_MS : ONION_POLL_INTERVAL_MS;
          entries[i].nextPollMs = now + delay;
          nextCallMs = now + ONION_MIN_CALL_GAP_MS;
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
}  // namespace

void OnionFeed::begin() {
  Http::begin();
  mutex = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(taskFn, "OnionFeed", 12288, nullptr, 1, nullptr, 0);
}

OnionFeed::History OnionFeed::history(const char* url) {
  xSemaphoreTake(mutex, portMAX_DELAY);
  History h;
  for (int i = 0; i < entryCount; i++) {
    if (strcmp(entries[i].url, url) == 0) {
      h = entries[i].history;
      break;
    }
  }
  xSemaphoreGive(mutex);
  return h;
}
