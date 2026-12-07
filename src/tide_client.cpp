#include "tide_client.h"
#include "config.h"
#include "net_client.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ============================================================================
// NOAA Tide Station Notes
// Primary harmonic reference: 9439040 (Astoria, OR - Tongue Point)
// Subordinate station: TWC0883 (Warrenton, Skipanon River, OR)
//   Offsets relative to Astoria (9439040):
//     - High tide time: -13 minutes (earlier than Astoria)
//     - Low tide time:  -19 minutes (earlier than Astoria)
//     - Height offset:  +0.1 ft
// Controlled via TIDE_APPLY_WARRENTON_OFFSET in include/config.h.
// ============================================================================

namespace TideClient {

namespace {

// Parses NOAA timestamp "YYYY-MM-DD HH:MM" in local time (TZ already set to Pacific).
bool parseNoaaLocalTime(const char* ts, time_t& outEpoch) {
    if (!ts || strlen(ts) < 16) return false;
    struct tm t = {};
    if (sscanf(ts, "%d-%d-%d %d:%d",
               &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min) != 5) {
        return false;
    }
    t.tm_year -= 1900;
    t.tm_mon  -= 1;
    t.tm_isdst = -1; // Let POSIX TZ determine DST
    outEpoch = mktime(&t);
    return outEpoch > 0;
}

void formatShortTime(time_t epoch, char* buf, size_t len) {
    struct tm t = {};
    localtime_r(&epoch, &t);
    int hour12 = t.tm_hour % 12;
    if (hour12 == 0) hour12 = 12;
    const char* ampm = (t.tm_hour < 12) ? "AM" : "PM";
    snprintf(buf, len, "%d:%02d %s", hour12, t.tm_min, ampm);
}

void formatDateYmd(time_t epoch, char* buf, size_t len) {
    struct tm t = {};
    localtime_r(&epoch, &t);
    strftime(buf, len, "%Y%m%d", &t);
}

bool fetchHiLo(const char* beginYmd, const char* endYmd, time_t nowEpoch, TideData& out) {
    char url[256];
    snprintf(url, sizeof(url),
             "https://api.tidesandcurrents.noaa.gov/api/prod/datagetter"
             "?product=predictions&format=json&interval=hilo&station=%s"
             "&begin_date=%s&end_date=%s&datum=MLLW&time_zone=lst_ldt"
             "&units=english&application=warrenton_dashboard",
             NOAA_STATION_ID, beginYmd, endYmd);

    JsonDocument doc;
    if (!NetClient::getJson(url, doc)) {
        return false;
    }

    JsonArray preds = doc["predictions"].as<JsonArray>();
    if (preds.isNull() || preds.size() == 0) {
        Serial.println("[tide] Empty hilo predictions");
        return false;
    }

    uint8_t count = 0;
    for (JsonObject p : preds) {
        if (count >= MAX_TIDE_EVENTS) break;
        const char* tStr = p["t"] | "";
        const char* vStr = p["v"] | "0";
        const char* typeStr = p["type"] | "H";

        time_t evEpoch = 0;
        if (!parseNoaaLocalTime(tStr, evEpoch)) continue;

        float h = strtof(vStr, nullptr);
        char typeChar = (typeStr[0] == 'L') ? 'L' : 'H';

        if (TIDE_APPLY_WARRENTON_OFFSET) {
            int offsetMin = (typeChar == 'H') ? TIDE_HIGH_TIME_OFFSET_MIN : TIDE_LOW_TIME_OFFSET_MIN;
            evEpoch += (time_t)offsetMin * 60;
            h += TIDE_HEIGHT_OFFSET_FT;
        }

        // Keep events from 6h ago onwards so curve peak labels & upcoming highs/lows are covered
        if (evEpoch < nowEpoch - 6 * 3600) continue;

        TideEvent& ev = out.events[count++];
        ev.epoch = (uint32_t)evEpoch;
        ev.heightFt = h;
        ev.type = typeChar;
        formatShortTime(evEpoch, ev.timeLabel, sizeof(ev.timeLabel));
    }

    out.numEvents = count;
    Serial.printf("[tide] Loaded %u hilo events\n", (unsigned)out.numEvents);
    return count > 0;
}

bool fetchHourlyCurve(const char* beginYmd, const char* endYmd, time_t nowEpoch, TideData& out) {
    char url[256];
    snprintf(url, sizeof(url),
             "https://api.tidesandcurrents.noaa.gov/api/prod/datagetter"
             "?product=predictions&format=json&interval=h&station=%s"
             "&begin_date=%s&end_date=%s&datum=MLLW&time_zone=lst_ldt"
             "&units=english&application=warrenton_dashboard",
             NOAA_STATION_ID, beginYmd, endYmd);

    JsonDocument doc;
    if (!NetClient::getJson(url, doc)) {
        return false;
    }

    JsonArray preds = doc["predictions"].as<JsonArray>();
    if (preds.isNull() || preds.size() == 0) {
        Serial.println("[tide] Empty hourly predictions");
        return false;
    }

    uint8_t count = 0;
    for (JsonObject p : preds) {
        if (count >= MAX_TIDE_POINTS) break;
        const char* tStr = p["t"] | "";
        const char* vStr = p["v"] | "0";

        time_t ptEpoch = 0;
        if (!parseNoaaLocalTime(tStr, ptEpoch)) continue;
        if (ptEpoch < nowEpoch - 5 * 3600 || ptEpoch > nowEpoch + 23 * 3600) continue;

        float h = strtof(vStr, nullptr);
        if (TIDE_APPLY_WARRENTON_OFFSET) {
            h += TIDE_HEIGHT_OFFSET_FT;
        }

        out.points[count].epoch = (uint32_t)ptEpoch;
        out.points[count].heightFt = h;
        count++;
    }

    out.numPoints = count;
    Serial.printf("[tide] Loaded %u hourly points\n", (unsigned)out.numPoints);
    return count > 0;
}

bool fetchObserved(TideData& out) {
    char url[256];
    snprintf(url, sizeof(url),
             "https://api.tidesandcurrents.noaa.gov/api/prod/datagetter"
             "?product=water_level&format=json&station=%s&range=2"
             "&datum=MLLW&time_zone=lst_ldt&units=english&application=warrenton_dashboard",
             NOAA_STATION_ID);

    JsonDocument doc;
    if (!NetClient::getJson(url, doc)) {
        return false;
    }

    JsonArray data = doc["data"].as<JsonArray>();
    if (data.isNull() || data.size() == 0) {
        Serial.println("[tide] No observed water_level data");
        return false;
    }

    size_t n = data.size();
    JsonObject latest = data[n - 1];
    const char* latestV = latest["v"] | "";
    const char* latestT = latest["t"] | "";
    if (latestV[0] == '\0') return false;

    float curFt = strtof(latestV, nullptr);
    if (TIDE_APPLY_WARRENTON_OFFSET) {
        curFt += TIDE_HEIGHT_OFFSET_FT;
    }
    out.observedFt = curFt;
    out.hasObserved = true;

    time_t obsEpoch = 0;
    if (parseNoaaLocalTime(latestT, obsEpoch)) {
        formatShortTime(obsEpoch, out.observedTime, sizeof(out.observedTime));
    } else {
        strlcpy(out.observedTime, latestT, sizeof(out.observedTime));
    }

    // Compare against reading ~30 min earlier (5 samples back at 6-min cadence)
    size_t prevIdx = (n >= 6) ? (n - 6) : 0;
    const char* prevV = data[prevIdx]["v"] | "";
    if (prevV[0] != '\0') {
        float prevFt = strtof(prevV, nullptr) + (TIDE_APPLY_WARRENTON_OFFSET ? TIDE_HEIGHT_OFFSET_FT : 0.0f);
        float delta = curFt - prevFt;
        if (delta > 0.08f)       out.trend = 1;
        else if (delta < -0.08f) out.trend = -1;
        else                     out.trend = 0;
    } else {
        out.trend = 0;
    }

    Serial.printf("[tide] Observed: %.2f ft (%s) at %s\n",
                  out.observedFt,
                  out.trend > 0 ? "Rising" : (out.trend < 0 ? "Falling" : "Steady"),
                  out.observedTime);
    return true;
}

} // namespace

bool fetch(time_t nowEpoch, TideData& out) {
    char beginYmd[16];
    char endYmd[16];
    formatDateYmd(nowEpoch - 4 * 3600, beginYmd, sizeof(beginYmd));
    formatDateYmd(nowEpoch + 24 * 3600, endYmd, sizeof(endYmd));

    TideData next = out; // Preserve previous valid data on partial failure
    bool okHiLo = fetchHiLo(beginYmd, endYmd, nowEpoch, next);
    bool okHourly = fetchHourlyCurve(beginYmd, endYmd, nowEpoch, next);
    bool okObs = fetchObserved(next);

    if (okHiLo || okHourly || okObs) {
        next.valid = (next.numEvents > 0 || next.numPoints > 0);
        out = next;
        return true;
    }
    return false;
}

} // namespace TideClient
