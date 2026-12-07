#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace NetClient {

struct HeaderPair {
    const char* name;
    const char* value;
};

// Performs an HTTPS GET request and deserializes JSON into `doc` (optionally using `filter`).
// Returns true on HTTP 2xx and valid JSON parse.
bool getJson(const char* url,
             JsonDocument& doc,
             const JsonDocument* filter = nullptr,
             const HeaderPair* headers = nullptr,
             size_t numHeaders = 0);

// Performs an HTTPS POST request with JSON body and deserializes JSON into `doc`.
bool postJson(const char* url,
              const char* jsonBody,
              JsonDocument& doc,
              const JsonDocument* filter = nullptr,
              const HeaderPair* headers = nullptr,
              size_t numHeaders = 0);

} // namespace NetClient
