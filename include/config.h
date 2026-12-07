#pragma once

// ============================================================================
// Warrenton, Oregon Dashboard Configuration
// Target: Seeed Studio reTerminal E1002 (ESP32-S3 + 800x480 Spectra 6)
// ============================================================================

// Geographic coordinates: Warrenton, OR
constexpr double WARRENTON_LAT = 46.165;
constexpr double WARRENTON_LON = -123.924;

// Hardware pins (reTerminal E1002)
constexpr int PIN_KEY0_BUTTON = 3; // Green user button (right), active-LOW (RTC wakeup capable)
constexpr int PIN_KEY1_BUTTON = 4; // White user button (middle / Next), active-LOW
constexpr int PIN_KEY2_BUTTON = 5; // White user button (left / Prev), active-LOW
constexpr int PIN_USER_LED    = 6; // Green user LED, active-LOW
constexpr int PIN_BAT_ADC     = 1; // Battery voltage ADC
constexpr int PIN_BAT_EN      = 21; // Battery divider MOSFET enable (active-HIGH)

// Timezone (POSIX TZ string for America/Los_Angeles: PST8PDT,M3.2.0,M11.1.0)
constexpr const char* TZ_PACIFIC = "PST8PDT,M3.2.0,M11.1.0";
constexpr const char* NTP_SERVER_1 = "pool.ntp.org";
constexpr const char* NTP_SERVER_2 = "time.nist.gov";

// Refresh schedule & overnight quiet hours (Pacific Time, 24h clock)
// Active hours: 05:00 through 20:00 (inclusive of 5:00 AM, stops refreshing after 8:00 PM)
constexpr int ACTIVE_HOUR_START = 5;  // 5:00 AM PT
constexpr int ACTIVE_HOUR_END   = 20; // 8:00 PM PT (20:00 -> quiet hours 20:01..04:59)
constexpr int REFRESH_INTERVAL_MINUTES = 60;
constexpr uint64_t GAS_REFRESH_INTERVAL_SECONDS = 24ULL * 3600ULL;

// NOAA CO-OPS Tide Station
// Primary harmonic station: 9439040 (Astoria, OR - Tongue Point)
// Note on Warrenton subordinate station:
//   NOAA subordinate station TWC0883 (Warrenton, Skipanon River, OR) is referenced
//   to Astoria (9439040) with approximate offsets:
//     - High tide time offset: -13 minutes (earlier than Astoria)
//     - Low tide time offset:  -19 minutes (earlier than Astoria)
//     - Height offset:         +0.1 ft
//   Set TIDE_APPLY_WARRENTON_OFFSET to true if you want subordinate adjustments applied.
constexpr const char* NOAA_STATION_ID   = "9439040";
constexpr const char* NOAA_STATION_NAME = "Astoria (9439040)";
constexpr bool TIDE_APPLY_WARRENTON_OFFSET = false;
constexpr int  TIDE_HIGH_TIME_OFFSET_MIN   = -13;
constexpr int  TIDE_LOW_TIME_OFFSET_MIN    = -19;
constexpr float TIDE_HEIGHT_OFFSET_FT      = 0.1f;

// Pinned Gas Stations in Warrenton, OR (fetched once per 24h via Places API New)
struct PinnedGasStation {
    const char* label;     // Display label on dashboard
    const char* textQuery; // Places API (New) searchText query
    const char* placeId;   // Optional direct Place ID (if set, skips searchText)
};

constexpr PinnedGasStation PINNED_GAS_STATIONS[] = {
    {
        "Costco Gas",
        "Costco Gas Station 1804 SE Ensign Ln Warrenton OR 97146",
        ""
    },
    {
        "Fred Meyer",
        "Fred Meyer Fuel Center 695 S Oregon Coast Hwy Warrenton OR 97146",
        ""
    },
    {
        "Shell",
        "Shell 58 E Harbor St Warrenton OR 97146",
        ""
    }
};
constexpr size_t NUM_PINNED_GAS_STATIONS = sizeof(PINNED_GAS_STATIONS) / sizeof(PINNED_GAS_STATIONS[0]);
