#pragma once

#include <Arduino.h>
#include "config.h"

constexpr uint32_t DASHBOARD_RTC_MAGIC = 0x57415252; // "WARR"

enum class WeatherIconKind : uint8_t {
    CLEAR_DAY = 0,
    CLEAR_NIGHT,
    PARTLY_CLOUDY_DAY,
    PARTLY_CLOUDY_NIGHT,
    CLOUDY,
    LIGHT_RAIN,
    HEAVY_RAIN,
    THUNDERSTORM,
    FOG,
    SNOW,
    WINDY,
    UNKNOWN
};

struct WeatherData {
    bool valid;
    bool isDaytime;
    float tempF;
    float feelsLikeF;
    float highF;
    float lowF;
    float windMph;
    float gustMph;
    int16_t humidityPct;
    int16_t precipChancePct;
    WeatherIconKind icon;
    char conditionType[40];
    char conditionDesc[48];
    char windDir[8];
};

struct GasStationData {
    bool valid;
    bool hasRegular;
    bool hasMidgrade;
    bool hasPremium;
    bool hasDiesel;
    float regularPrice;
    float midgradePrice;
    float premiumPrice;
    float dieselPrice;
    char label[24];
    char placeId[64];
};

struct GasData {
    bool anyValid;
    uint32_t lastFetchEpoch;
    GasStationData stations[NUM_PINNED_GAS_STATIONS];
};

struct TideEvent {
    uint32_t epoch;
    float heightFt;
    char type; // 'H' or 'L'
    char timeLabel[12];
};

struct TidePoint {
    uint32_t epoch;
    float heightFt;
};

constexpr size_t MAX_TIDE_EVENTS = 10;
constexpr size_t MAX_TIDE_POINTS = 48;

struct TideData {
    bool valid;
    bool hasObserved;
    float observedFt;
    int8_t trend; // -1 = Falling, 0 = Steady, +1 = Rising
    char observedTime[20];
    uint8_t numEvents;
    TideEvent events[MAX_TIDE_EVENTS];
    uint8_t numPoints;
    TidePoint points[MAX_TIDE_POINTS];
};

struct AstroData {
    bool valid;
    bool hasSunrise;
    bool hasSunset;
    bool hasMoonrise;
    bool hasMoonset;
    bool moonriseNextDay;
    bool moonsetNextDay;
    uint32_t sunriseEpoch;
    uint32_t sunsetEpoch;
    uint32_t moonriseEpoch;
    uint32_t moonsetEpoch;
    float moonPhaseFrac;   // 0.0=New, 0.25=First Q, 0.5=Full, 0.75=Last Q
    float moonIllumFrac;   // 0.0..1.0 illuminated fraction
    char moonPhaseName[20];
};

struct DashboardState {
    uint32_t magic;
    uint32_t bootCount;
    uint32_t lastRefreshEpoch;
    WeatherData weather;
    AstroData astro;
    GasData gas;
    TideData tide;
};
