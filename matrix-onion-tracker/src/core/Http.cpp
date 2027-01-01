#include "Http.h"

#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <freertos/idf_additions.h>

namespace {
SemaphoreHandle_t mutex;
WiFiClientSecure secureClient;
WiFiClient plainClient;
HTTPClient http;

class BodyStream : public Stream {
 public:
  explicit BodyStream(String& value) : value_(value) {}

  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}

  size_t write(uint8_t data) override { return write(&data, 1); }
  size_t write(const uint8_t* data, size_t size) override {
    if (!size) return 0;
    return value_.concat(data, (unsigned int)size) ? size : 0;
  }

 private:
  String& value_;
};

class CallbackStream : public Stream {
 public:
  CallbackStream(Http::TextHandler handler, void* context) : handler_(handler), context_(context) {}

  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}

  size_t write(uint8_t data) override { return write(&data, 1); }
  size_t write(const uint8_t* data, size_t size) override {
    if (!size) return 0;
    return handler_(data, size, context_) ? size : 0;
  }

 private:
  Http::TextHandler handler_;
  void* context_;
};

bool requestBody(HTTPClient& client, const String& url, Stream& output) {
  int code = client.GET();
  if (code != 200) {
    Serial.printf("Http: HTTP %d (%s) for %s\n", code, client.errorToString(code).c_str(), url.c_str());
    client.end();
    return false;
  }

  uint32_t started = millis();
  int result = client.writeToStream(&output);
  Serial.printf("Http: body read %d, size %d, %u ms for %s\n",
                result, client.getSize(), (unsigned)(millis() - started), url.c_str());
  if (result < 0) {
    Serial.printf("Http: body read failed (%s) for %s\n", client.errorToString(result).c_str(), url.c_str());
    client.end();
    return false;
  }
  client.end();
  return true;
}

void configureHttp(HTTPClient& client) {
  // Connection-close responses avoid blocking on chunked keep-alive reads.
  client.useHTTP10(true);
  client.setConnectTimeout(4000);
  client.setTimeout(4000);
}

bool getBody(const String& url, Stream& output) {
  if (!mutex) return false;
  xSemaphoreTake(mutex, portMAX_DELAY);

  // Reuse the clients so HTTPClient never outlives a local secure client.
  http.end();
  secureClient.stop();
  plainClient.stop();

  bool ok = false;
  if (url.startsWith("https://")) {
    secureClient.setInsecure();
    secureClient.setHandshakeTimeout(4);  // seconds
    secureClient.setConnectionTimeout(4000);
    secureClient.setTimeout(4000);
    configureHttp(http);
    if (http.begin(secureClient, url)) {
      ok = requestBody(http, url, output);
      if (!ok) {
        char error[128];
        secureClient.lastError(error, sizeof(error));
        Serial.printf("Http: TLS error '%s', heap %u, largest %u\n", error,
                      (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
      }
    } else {
      Serial.printf("Http: begin() failed for %s\n", url.c_str());
      http.end();
    }
  } else {
    configureHttp(http);
    if (http.begin(plainClient, url)) {
      ok = requestBody(http, url, output);
    } else {
      Serial.printf("Http: begin() failed for %s\n", url.c_str());
      http.end();
    }
  }

  xSemaphoreGive(mutex);
  return ok;
}
}  // namespace

void Http::begin() {
  if (!mutex) mutex = xSemaphoreCreateMutex();
}

bool Http::getJson(const String& url, JsonDocument& doc) {
  String body;
  BodyStream stream(body);
  if (!getBody(url, stream)) return false;
  DeserializationError err = deserializeJson(doc, body);
  if (err) {
    Serial.printf("Http: JSON parse failed: %s\n", err.c_str());
    return false;
  }
  return true;
}

bool Http::getText(const String& url, TextHandler handler, void* context) {
  if (!handler) return false;
  CallbackStream stream(handler, context);
  return getBody(url, stream);
}
