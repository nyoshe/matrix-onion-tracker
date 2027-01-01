#pragma once

#include "../config.h"

// Persisted onion links, managed from the web config portal. The feed and
// screens use snapshots/URL lookups so list edits do not relabel history.
namespace OnionStore {
void begin();  // call once from setup(), before ConfigPortal::begin()

constexpr int kLabelLen = 32;
constexpr int kUrlLen = 256;
constexpr int kApiBaseLen = 256;

struct Entry {
  char label[kLabelLen] = "";
  char url[kUrlLen] = "";
};

struct Snapshot {
  int count = 0;
  Entry entries[MAX_ONION_LINKS];
  char apiBase[kApiBaseLen] = "";
};

Snapshot snapshot();
int count();
const char* label(int i);
const char* url(int i);
const char* apiBase();

// Adds a link or updates its label. URL must contain an http(s) .onion host.
int add(const char* label, const char* url);
bool remove(int i);
bool setApiBase(const char* base);
}  // namespace OnionStore
