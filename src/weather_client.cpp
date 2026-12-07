#include "weather_client.h"
#include "config.h"
#include "net_client.h"
#include "weather_art.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>

namespace WeatherClient {

namespace {

void abbreviateCardinal(const char* cardinal, char* out, size_t outSize) {
    if (!cardinal || cardinal[0] == '\0') {
        strlcpy(out, "--", outSize);
        return;
    }
    struct MapEntry { const char* full; const char* abbr; };
    static const MapEntry kMap[] = {
        { "NORTH", "N" }, { "NORTH_NORTHEAST", "NNE" }, { "NORTHEAST", "NE" },
        { "EAST_NORTHEAST", "ENE" }, { "EAST", "E" }, { "EAST_SOUTHEAST", "ESE" },
        { "SOUTHEAST", "SE" }, { "SOUTH_SOUTHEAST", "SSE" }, { "SOUTH", "S" },
        { "SOUTH_SOUTHWEST", "SSW" }, { "SOUTHWEST", "SW" }, { "WEST_SOUTHWEST", "WSW" },
        { "WEST", "W" }, { "WEST_NORTHWEST", "WNW" }, { "NORTHWEST", "NW" },
        { "NORTH_NORTHWEST", "NNW" }, { "CALM", "Calm" }
    };
    for (const auto& m : kMap) {
        if (strcmp(cardinal, m.full) == 0) {
            strlcpy(out, m.abbr, outSize);
            return;
        }
    }
    strlcpy(out, cardinal, outSize);
}

bool fetchCurrent(const char* apiKey, WeatherData& out) {
    char url[256];
    snprintf(url, sizeof(url),
             "https://weather.googleapis.com/v1/currentConditions:lookup"
             "?key=%s&location.latitude=%.4f&location.longitude=%.4f&unitsSystem=IMPERIAL",
             apiKey, WARRENTON_LAT, WARRENTON_LON);

    JsonDocument filter;
    filter["isDaytime"] = true;
    filter["temperature"]["degrees"] = true;
    filter["feelsLikeTemperature"]["degrees"] = true;
    filter["relativeHumidity"] = true;
    filter["weatherCondition"]["type"] = true;
    filter["weatherCondition"]["description"]["text"] = true;
    filter["wind"]["speed"]["value"] = true;
    filter["wind"]["gust"]["value"] = true;
    filter["wind"]["direction"]["cardinal"] = true;

    JsonDocument doc;
    if (!NetClient::getJson(url, doc, &filter)) {
        return false;
    }

    if (doc["temperature"]["degrees"].isNull()) {
        Serial.println("[weather] Missing temperature in currentConditions response");
        return false;
    }

    out.isDaytime   = doc["isDaytime"] | true;
    out.tempF       = doc["temperature"]["degrees"] | 0.0f;
    out.feelsLikeF  = doc["feelsLikeTemperature"]["degrees"] | out.tempF;
    out.humidityPct = doc["relativeHumidity"] | 0;
    out.windMph     = doc["wind"]["speed"]["value"] | 0.0f;
    out.gustMph     = doc["wind"]["gust"]["value"] | 0.0f;

    const char* condType = doc["weatherCondition"]["type"] | "UNKNOWN";
    const char* condDesc = doc["weatherCondition"]["description"]["text"] | "Unknown";
    const char* windCard = doc["wind"]["direction"]["cardinal"] | "";

    strlcpy(out.conditionType, condType, sizeof(out.conditionType));
    strlcpy(out.conditionDesc, condDesc, sizeof(out.conditionDesc));
    abbreviateCardinal(windCard, out.windDir, sizeof(out.windDir));
    out.icon = WeatherArt::classifyCondition(out.conditionType, out.isDaytime);
    out.valid = true;

    Serial.printf("[weather] Current: %.1fF (feels %.1fF), %s (%s), Wind %.0f %s, RH %d%%\n",
                  out.tempF, out.feelsLikeF, out.conditionDesc, out.conditionType,
                  out.windMph, out.windDir, (int)out.humidityPct);
    return true;
}

bool fetchDailyForecast(const char* apiKey, WeatherData& out) {
    char url[256];
    snprintf(url, sizeof(url),
             "https://weather.googleapis.com/v1/forecast/days:lookup"
             "?key=%s&location.latitude=%.4f&location.longitude=%.4f&days=1&unitsSystem=IMPERIAL",
             apiKey, WARRENTON_LAT, WARRENTON_LON);

    JsonDocument filter;
    JsonObject fDay = filter["forecastDays"][0].to<JsonObject>();
    fDay["maxTemperature"]["degrees"] = true;
    fDay["minTemperature"]["degrees"] = true;
    fDay["daytimeForecast"]["precipitation"]["probability"]["percent"] = true;
    fDay["nighttimeForecast"]["precipitation"]["probability"]["percent"] = true;

    JsonDocument doc;
    if (!NetClient::getJson(url, doc, &filter)) {
        return false;
    }

    JsonArray days = doc["forecastDays"].as<JsonArray>();
    if (days.isNull() || days.size() == 0) {
        Serial.println("[weather] Empty forecastDays array");
        return false;
    }

    JsonObject today = days[0];
    if (!today["maxTemperature"]["degrees"].isNull()) {
        out.highF = today["maxTemperature"]["degrees"] | out.tempF;
    }
    if (!today["minTemperature"]["degrees"].isNull()) {
        out.lowF = today["minTemperature"]["degrees"] | out.tempF;
    }

    int dayPrecip   = today["daytimeForecast"]["precipitation"]["probability"]["percent"] | -1;
    int nightPrecip = today["nighttimeForecast"]["precipitation"]["probability"]["percent"] | -1;
    if (dayPrecip >= 0 || nightPrecip >= 0) {
        out.precipChancePct = (int16_t)max(dayPrecip, nightPrecip);
    }

    Serial.printf("[weather] Forecast: Hi %.0fF / Lo %.0fF, Precip %d%%\n",
                  out.highF, out.lowF, (int)out.precipChancePct);
    return true;
}

} // namespace

bool fetch(const char* apiKey, WeatherData& out) {
    if (!apiKey || apiKey[0] == '\0') {
        Serial.println("[weather] Missing GOOGLE_MAPS_API_KEY");
        return false;
    }

    bool okCurr = fetchCurrent(apiKey, out);
    bool okFcst = fetchDailyForecast(apiKey, out);
    if (okCurr && !okFcst && out.highF == 0.0f && out.lowF == 0.0f) {
        out.highF = out.tempF;
        out.lowF  = out.tempF;
    }
    return okCurr;
}

} // namespace WeatherClient
