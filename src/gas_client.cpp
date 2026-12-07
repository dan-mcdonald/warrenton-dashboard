#include "gas_client.h"
#include "config.h"
#include "net_client.h"
#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace GasClient {

namespace {

float parseMoney(JsonObject priceObj) {
    if (priceObj.isNull()) return 0.0f;
    // Places API returns units as string (e.g., "3") and nanos as int64 (e.g., 499000000)
    double units = 0.0;
    if (priceObj["units"].is<const char*>()) {
        units = strtod(priceObj["units"].as<const char*>(), nullptr);
    } else {
        units = priceObj["units"] | 0.0;
    }
    double nanos = priceObj["nanos"] | 0.0;
    double total = units + nanos / 1e9;
    return (float)total;
}

void parseFuelOptions(JsonObject placeObj, GasStationData& st) {
    const char* id = placeObj["id"] | "";
    if (id[0] != '\0') {
        strlcpy(st.placeId, id, sizeof(st.placeId));
    }

    JsonArray prices = placeObj["fuelOptions"]["fuelPrices"].as<JsonArray>();
    if (prices.isNull() || prices.size() == 0) {
        Serial.printf("[gas] %s: no fuelPrices in response\n", st.label);
        return;
    }

    bool gotAny = false;
    // Clear previous fuel flags only once we have a fresh fuelPrices array
    st.hasRegular  = false;
    st.hasMidgrade = false;
    st.hasPremium  = false;
    st.hasDiesel   = false;

    for (JsonObject fp : prices) {
        const char* type = fp["type"] | "";
        float val = parseMoney(fp["price"].as<JsonObject>());
        if (val <= 0.0f) continue;

        if (strcmp(type, "REGULAR_UNLEADED") == 0) {
            st.regularPrice = val;
            st.hasRegular = true;
            gotAny = true;
        } else if (strcmp(type, "MIDGRADE") == 0) {
            st.midgradePrice = val;
            st.hasMidgrade = true;
            gotAny = true;
        } else if (strcmp(type, "PREMIUM") == 0) {
            st.premiumPrice = val;
            st.hasPremium = true;
            gotAny = true;
        } else if (strcmp(type, "DIESEL") == 0) {
            st.dieselPrice = val;
            st.hasDiesel = true;
            gotAny = true;
        }
    }

    if (gotAny) {
        st.valid = true;
        Serial.printf("[gas] %s: Reg $%.2f | Prem $%.2f | Dsl $%.2f\n",
                      st.label,
                      st.hasRegular ? st.regularPrice : 0.0f,
                      st.hasPremium ? st.premiumPrice : 0.0f,
                      st.hasDiesel ? st.dieselPrice : 0.0f);
    }
}

bool fetchByPlaceId(const char* apiKey, const char* placeId, GasStationData& st) {
    char url[192];
    snprintf(url, sizeof(url), "https://places.googleapis.com/v1/places/%s", placeId);

    const NetClient::HeaderPair headers[] = {
        { "X-Goog-Api-Key", apiKey },
        { "X-Goog-FieldMask", "id,displayName,fuelOptions" }
    };

    JsonDocument doc;
    if (!NetClient::getJson(url, doc, nullptr, headers, 2)) {
        return false;
    }

    parseFuelOptions(doc.as<JsonObject>(), st);
    return st.valid;
}

bool fetchBySearchText(const char* apiKey, const char* textQuery, GasStationData& st) {
    const char* url = "https://places.googleapis.com/v1/places:searchText";

    JsonDocument bodyDoc;
    bodyDoc["textQuery"] = textQuery;
    bodyDoc["pageSize"] = 1;
    String bodyStr;
    serializeJson(bodyDoc, bodyStr);

    const NetClient::HeaderPair headers[] = {
        { "Content-Type", "application/json" },
        { "X-Goog-Api-Key", apiKey },
        { "X-Goog-FieldMask", "places.id,places.displayName,places.fuelOptions" }
    };

    JsonDocument doc;
    if (!NetClient::postJson(url, bodyStr.c_str(), doc, nullptr, headers, 3)) {
        return false;
    }

    JsonArray places = doc["places"].as<JsonArray>();
    if (places.isNull() || places.size() == 0) {
        Serial.printf("[gas] %s: searchText returned 0 places\n", st.label);
        return false;
    }

    parseFuelOptions(places[0].as<JsonObject>(), st);
    return st.valid;
}

} // namespace

bool fetch(const char* apiKey, time_t nowEpoch, GasData& out) {
    if (!apiKey || apiKey[0] == '\0') {
        Serial.println("[gas] Missing GOOGLE_MAPS_API_KEY");
        return false;
    }

    bool anyOk = false;
    for (size_t i = 0; i < NUM_PINNED_GAS_STATIONS; ++i) {
        GasStationData& st = out.stations[i];
        strlcpy(st.label, PINNED_GAS_STATIONS[i].label, sizeof(st.label));

        // Prefer configured Place ID, then RTC-cached Place ID, else searchText
        const char* pid = PINNED_GAS_STATIONS[i].placeId;
        if ((!pid || pid[0] == '\0') && st.placeId[0] != '\0') {
            pid = st.placeId;
        }

        bool ok = false;
        if (pid && pid[0] != '\0') {
            ok = fetchByPlaceId(apiKey, pid, st);
        }
        if (!ok) {
            ok = fetchBySearchText(apiKey, PINNED_GAS_STATIONS[i].textQuery, st);
        }
        if (ok) anyOk = true;
    }

    if (anyOk) {
        out.anyValid = true;
        out.lastFetchEpoch = (uint32_t)nowEpoch;
    }
    return anyOk;
}

} // namespace GasClient
