#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

// Shared, serialized HTTP text/JSON client for the background feed tasks.
namespace Http {
typedef bool (*TextHandler)(const uint8_t* data, size_t size, void* context);

void begin();
bool getJson(const String& url, JsonDocument& doc);
bool getText(const String& url, TextHandler handler, void* context);
}  // namespace Http
