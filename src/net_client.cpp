#include "net_client.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

namespace NetClient {

namespace {

constexpr uint32_t HTTP_TIMEOUT_MS = 12000;

bool executeRequest(const char* method,
                    const char* url,
                    const char* body,
                    JsonDocument& doc,
                    const JsonDocument* filter,
                    const HeaderPair* headers,
                    size_t numHeaders) {
    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(HTTP_TIMEOUT_MS / 1000);

    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    http.setReuse(false);
    http.useHTTP10(true); // Ensures stream reads cleanly without chunked transfer overhead

    if (!http.begin(client, url)) {
        Serial.printf("[net] http.begin failed: %s\n", url);
        return false;
    }

    for (size_t i = 0; i < numHeaders; ++i) {
        if (headers[i].name && headers[i].value) {
            http.addHeader(headers[i].name, headers[i].value);
        }
    }

    int code = -1;
    if (strcmp(method, "POST") == 0) {
        code = http.POST(body ? body : "{}");
    } else {
        code = http.GET();
    }

    if (code < 200 || code >= 300) {
        String errBody = http.getString();
        Serial.printf("[net] %s HTTP %d: %.200s\n", method, code, errBody.c_str());
        http.end();
        return false;
    }

    DeserializationError err;
    if (filter != nullptr) {
        err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(*filter));
    } else {
        err = deserializeJson(doc, http.getStream());
    }
    http.end();

    if (err) {
        Serial.printf("[net] JSON parse failed: %s\n", err.c_str());
        return false;
    }
    return true;
}

} // namespace

bool getJson(const char* url,
             JsonDocument& doc,
             const JsonDocument* filter,
             const HeaderPair* headers,
             size_t numHeaders) {
    return executeRequest("GET", url, nullptr, doc, filter, headers, numHeaders);
}

bool postJson(const char* url,
              const char* jsonBody,
              JsonDocument& doc,
              const JsonDocument* filter,
              const HeaderPair* headers,
              size_t numHeaders) {
    return executeRequest("POST", url, jsonBody, doc, filter, headers, numHeaders);
}

} // namespace NetClient
