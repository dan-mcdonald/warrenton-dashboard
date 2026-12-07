#ifdef WEATHER_DEMO_MODE

#include "weather_demo.h"

#include <Arduino.h>
#include <driver/rtc_io.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "astro_calc.h"
#include "config.h"
#include "dashboard_data.h"
#include "display_ui.h"
#include "weather_art.h"

namespace WeatherDemo {

namespace {

constexpr int SCREEN_W = 800;
constexpr int SCREEN_H = 480;
constexpr uint32_t DEBOUNCE_MS = 40;

struct WeatherSample {
    WeatherIconKind kind;
    const char* enumName;
    const char* conditionType;
    const char* conditionDesc;
    bool isDaytime;
    float tempF;
    float feelsLikeF;
    float highF;
    float lowF;
    float windMph;
    float gustMph;
    const char* windDir;
    int16_t humidityPct;
    int16_t precipChancePct;
};

constexpr WeatherSample kSamples[] = {
    {
        WeatherIconKind::CLEAR_DAY, "CLEAR_DAY", "CLEAR", "Sunny",
        true, 68.0f, 67.0f, 72.0f, 52.0f, 8.0f, 10.0f, "NW", 54, 0
    },
    {
        WeatherIconKind::CLEAR_NIGHT, "CLEAR_NIGHT", "CLEAR", "Clear",
        false, 49.0f, 47.0f, 64.0f, 44.0f, 5.0f, 7.0f, "E", 78, 5
    },
    {
        WeatherIconKind::PARTLY_CLOUDY_DAY, "PARTLY_CLOUDY_DAY", "PARTLY_CLOUDY", "Partly Cloudy",
        true, 61.0f, 60.0f, 65.0f, 49.0f, 11.0f, 14.0f, "WNW", 66, 15
    },
    {
        WeatherIconKind::PARTLY_CLOUDY_NIGHT, "PARTLY_CLOUDY_NIGHT", "PARTLY_CLOUDY", "Partly Cloudy",
        false, 48.0f, 45.0f, 60.0f, 45.0f, 9.0f, 11.0f, "NW", 82, 20
    },
    {
        WeatherIconKind::CLOUDY, "CLOUDY", "MOSTLY_CLOUDY", "Mostly Cloudy",
        true, 55.0f, 53.0f, 58.0f, 48.0f, 12.0f, 15.0f, "W", 80, 30
    },
    {
        WeatherIconKind::LIGHT_RAIN, "LIGHT_RAIN", "LIGHT_RAIN", "Light Rain",
        true, 52.0f, 49.0f, 55.0f, 46.0f, 14.0f, 18.0f, "SW", 91, 75
    },
    {
        WeatherIconKind::HEAVY_RAIN, "HEAVY_RAIN", "HEAVY_RAIN", "Heavy Rain",
        true, 50.0f, 46.0f, 53.0f, 45.0f, 22.0f, 34.0f, "SSW", 96, 95
    },
    {
        WeatherIconKind::THUNDERSTORM, "THUNDERSTORM", "THUNDERSTORM", "Thunderstorm",
        true, 54.0f, 51.0f, 57.0f, 47.0f, 26.0f, 42.0f, "SW", 94, 100
    },
    {
        WeatherIconKind::FOG, "FOG", "FOG", "Coastal Fog",
        true, 51.0f, 50.0f, 56.0f, 47.0f, 4.0f, 6.0f, "W", 98, 10
    },
    {
        WeatherIconKind::SNOW, "SNOW", "LIGHT_SNOW", "Light Snow",
        true, 31.0f, 25.0f, 34.0f, 27.0f, 10.0f, 14.0f, "NE", 88, 85
    },
    {
        WeatherIconKind::WINDY, "WINDY", "WINDY", "Windy",
        true, 56.0f, 50.0f, 59.0f, 48.0f, 28.0f, 44.0f, "WNW", 72, 25
    },
    {
        WeatherIconKind::UNKNOWN, "UNKNOWN", "UNKNOWN", "Unknown Condition",
        true, 57.0f, 56.0f, 61.0f, 49.0f, 7.0f, 9.0f, "W", 75, 10
    }
};

constexpr size_t kNumSamples = sizeof(kSamples) / sizeof(kSamples[0]);

struct ButtonState {
    int pin;
    bool lastReading;
    bool stableState;
    uint32_t lastChangeMs;
};

ButtonState g_btnPrev = { PIN_KEY2_BUTTON, HIGH, HIGH, 0 }; // Left white button (GPIO 5)
ButtonState g_btnNext = { PIN_KEY1_BUTTON, HIGH, HIGH, 0 }; // Middle white button (GPIO 4)
ButtonState g_btnGrid = { PIN_KEY0_BUTTON, HIGH, HIGH, 0 }; // Green button (GPIO 3)

size_t g_index = 0;
bool g_gridMode = false;

time_t makeMockEpoch(size_t sampleIdx, bool isDaytime) {
    // Spread the 12 QA screens across a full ~29.5-day lunar cycle starting June 18, 2026
    // so every weather graphic also demonstrates a distinct real moon phase + rise/set times.
    struct tm t = {};
    t.tm_year  = 2026 - 1900;
    t.tm_mon   = 5;  // June
    t.tm_mday  = 18 + (int)(sampleIdx * 2) + (int)(sampleIdx / 2);
    t.tm_hour  = isDaytime ? 14 : 21;
    t.tm_min   = isDaytime ? 30 : 45;
    t.tm_sec   = 0;
    t.tm_isdst = -1;
    return mktime(&t);
}

void formatTime12Label(time_t epoch, char* buf, size_t len) {
    struct tm t = {};
    localtime_r(&epoch, &t);
    int h = t.tm_hour % 12;
    if (h == 0) h = 12;
    snprintf(buf, len, "%d:%02d %s", h, t.tm_min, (t.tm_hour < 12) ? "AM" : "PM");
}

float evalMockTideFt(double hoursFromNow) {
    // Mixed semidiurnal Pacific NW tide curve (~-0.3 ft to +8.4 ft MLLW)
    const double w1 = 2.0 * PI / 12.42;
    const double w2 = 2.0 * PI / 24.84;
    return (float)(4.1 + 3.2 * sin(w1 * hoursFromNow + 0.35) + 1.1 * sin(w2 * hoursFromNow - 0.5));
}

void populateMockState(DashboardState& state, RenderStatus& status, size_t sampleIdx) {
    memset(&state, 0, sizeof(state));
    memset(&status, 0, sizeof(status));

    const WeatherSample& s = kSamples[sampleIdx];
    time_t nowEpoch = makeMockEpoch(sampleIdx, s.isDaytime);

    state.magic = DASHBOARD_RTC_MAGIC;
    state.bootCount = 1;
    state.lastRefreshEpoch = (uint32_t)nowEpoch;

    // Live offline NOAA sunrise/sunset + Meeus moon phase/rise/set
    AstroCalc::compute(nowEpoch, WARRENTON_LAT, WARRENTON_LON, state.astro);

    // Weather
    state.weather.valid           = true;
    state.weather.isDaytime       = s.isDaytime;
    state.weather.tempF           = s.tempF;
    state.weather.feelsLikeF      = s.feelsLikeF;
    state.weather.highF           = s.highF;
    state.weather.lowF            = s.lowF;
    state.weather.windMph         = s.windMph;
    state.weather.gustMph         = s.gustMph;
    state.weather.humidityPct     = s.humidityPct;
    state.weather.precipChancePct = s.precipChancePct;
    state.weather.icon            = s.kind;
    strlcpy(state.weather.conditionType, s.conditionType, sizeof(state.weather.conditionType));
    strlcpy(state.weather.conditionDesc, s.conditionDesc, sizeof(state.weather.conditionDesc));
    strlcpy(state.weather.windDir, s.windDir, sizeof(state.weather.windDir));

    // Mock Warrenton gas prices
    state.gas.anyValid = true;
    state.gas.lastFetchEpoch = (uint32_t)(nowEpoch - 1800);

    const float regPrices[3]  = { 3.49f, 3.59f, 3.89f };
    const float midPrices[3]  = { 0.00f, 3.79f, 4.09f };
    const float premPrices[3] = { 3.99f, 3.99f, 4.29f };
    const float dslPrices[3]  = { 0.00f, 4.19f, 4.39f };

    for (size_t i = 0; i < NUM_PINNED_GAS_STATIONS && i < 3; ++i) {
        GasStationData& st = state.gas.stations[i];
        st.valid = true;
        strlcpy(st.label, PINNED_GAS_STATIONS[i].label, sizeof(st.label));
        st.hasRegular   = true;
        st.regularPrice = regPrices[i];
        if (midPrices[i] > 0.0f) {
            st.hasMidgrade   = true;
            st.midgradePrice = midPrices[i];
        }
        st.hasPremium   = true;
        st.premiumPrice = premPrices[i];
        if (dslPrices[i] > 0.0f) {
            st.hasDiesel   = true;
            st.dieselPrice = dslPrices[i];
        }
    }

    // Mock 24h tide curve & high/low events
    state.tide.valid = true;
    state.tide.hasObserved = true;
    state.tide.observedFt = evalMockTideFt(0.0);
    state.tide.trend = (evalMockTideFt(0.25) > state.tide.observedFt) ? 1 : -1;

    // Hourly points from now - 4h through now + 24h (29 points)
    uint8_t ptCount = 0;
    for (int h = -4; h <= 24 && ptCount < MAX_TIDE_POINTS; ++h) {
        state.tide.points[ptCount].epoch    = (uint32_t)(nowEpoch + h * 3600);
        state.tide.points[ptCount].heightFt = evalMockTideFt((double)h);
        ++ptCount;
    }
    state.tide.numPoints = ptCount;

    // Detect local highs/lows at 15-minute resolution across [-3h, +21h]
    uint8_t evCount = 0;
    for (int q = -11; q <= 83 && evCount < MAX_TIDE_EVENTS; ++q) {
        float hPrev = evalMockTideFt((q - 1) * 0.25);
        float hCurr = evalMockTideFt(q * 0.25);
        float hNext = evalMockTideFt((q + 1) * 0.25);
        bool isHigh = (hCurr >= hPrev && hCurr > hNext);
        bool isLow  = (hCurr <= hPrev && hCurr < hNext);
        if (isHigh || isLow) {
            time_t evEpoch = nowEpoch + (time_t)(q * 900);
            TideEvent& ev = state.tide.events[evCount++];
            ev.epoch    = (uint32_t)evEpoch;
            ev.heightFt = hCurr;
            ev.type     = isHigh ? 'H' : 'L';
            formatTime12Label(evEpoch, ev.timeLabel, sizeof(ev.timeLabel));
        }
    }
    state.tide.numEvents = evCount;

    // RenderStatus
    status.nowEpoch         = nowEpoch;
    status.nextRefreshEpoch = nowEpoch + 3600;
    status.wifiConnected    = true;
    status.wifiBars         = 4;
    status.weatherFresh     = true;
    status.tideFresh        = true;
    status.gasFresh         = true;
    status.batteryPct       = -1;
}

void flushToDisplay(EPaper& epd, const char* label) {
    digitalWrite(PIN_USER_LED, LOW); // LED ON while refreshing e-paper
    Serial.printf("[demo] Rendering %s (Spectra 6 refresh ~35s)...\n", label);
    Serial.flush();
    uint32_t t0 = millis();
    epd.update();
    Serial.printf("[demo] Refresh complete in %lu ms. Ready for next button press.\n",
                  (unsigned long)(millis() - t0));
    digitalWrite(PIN_USER_LED, HIGH); // LED OFF when ready
}

void renderSingleView(EPaper& epd, size_t sampleIdx) {
    DashboardState state;
    RenderStatus status;
    populateMockState(state, status, sampleIdx);

    // Draw the exact production dashboard layout first
    DisplayUI::draw(epd, state, status);

    // Overlay QA badge cleanly in the right half of the blue header bar (x=488..798)
    const WeatherSample& s = kSamples[sampleIdx];
    epd.fillRect(488, 0, SCREEN_W - 488, 44, TFT_BLUE);

    char badgeBuf[48];
    snprintf(badgeBuf, sizeof(badgeBuf), "QA %u/%u: %s",
             (unsigned)(sampleIdx + 1), (unsigned)kNumSamples, s.enumName);

    epd.setFreeFont(nullptr);
    epd.setTextFont(2);
    int textW = epd.textWidth(badgeBuf);
    int pillW = min(SCREEN_W - 500, textW + 18);
    int pillX = SCREEN_W - 10 - pillW;
    epd.fillRoundRect(pillX, 8, pillW, 28, 5, TFT_YELLOW);
    epd.drawRoundRect(pillX, 8, pillW, 28, 5, TFT_BLACK);
    epd.setTextDatum(MC_DATUM);
    epd.setTextColor(TFT_BLACK, TFT_YELLOW);
    epd.drawString(badgeBuf, pillX + pillW / 2, 22);

    // Replace bottom-right footer hint with demo button legend
    epd.fillRect(584, 446, SCREEN_W - 584, 34, TFT_WHITE);
    epd.setFreeFont(nullptr);
    epd.setTextFont(2);
    epd.setTextDatum(TR_DATUM);
    epd.setTextColor(TFT_BLUE, TFT_WHITE);
    epd.drawString("K2:Prev  K0:Grid  K1:Next", SCREEN_W - 12, 454);

    flushToDisplay(epd, badgeBuf);
}

void renderGridView(EPaper& epd, size_t selectedIdx) {
    epd.setTextSize(1);
    epd.fillScreen(TFT_WHITE);

    // Header bar
    constexpr int HEADER_H = 42;
    constexpr int FOOTER_Y = 452;
    epd.fillRect(0, 0, SCREEN_W, HEADER_H, TFT_BLUE);
    epd.fillRect(0, HEADER_H, SCREEN_W, 2, TFT_BLACK);

    epd.setFreeFont(&FreeSansBold12pt7b);
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(TFT_WHITE, TFT_BLUE);
    epd.drawString("WEATHER ART QA - ALL 12", 14, 10);

    // 6 Spectra pigment swatches on the right for color calibration check
    const uint16_t palette[6] = {
        TFT_BLACK, TFT_WHITE, TFT_RED, TFT_YELLOW, TFT_BLUE, TFT_GREEN
    };
    const int swatchStartX = SCREEN_W - 14 - (6 * 24 - 4);
    for (int i = 0; i < 6; ++i) {
        int sx = swatchStartX + i * 24;
        epd.fillRoundRect(sx, 11, 20, 20, 3, palette[i]);
        epd.drawRoundRect(sx, 11, 20, 20, 3, (palette[i] == TFT_BLACK) ? TFT_WHITE : TFT_BLACK);
    }

    // 4 columns x 3 rows grid (each cell 200 x 136)
    constexpr int COLS = 4;
    constexpr int ROWS = 3;
    constexpr int CELL_W = SCREEN_W / COLS; // 200
    constexpr int CELL_H = (FOOTER_Y - (HEADER_H + 2)) / ROWS; // 136
    constexpr int GRID_TOP = HEADER_H + 2;

    for (int c = 1; c < COLS; ++c) {
        epd.drawLine(c * CELL_W, GRID_TOP, c * CELL_W, FOOTER_Y, TFT_BLACK);
    }
    for (int r = 1; r < ROWS; ++r) {
        epd.drawLine(0, GRID_TOP + r * CELL_H, SCREEN_W, GRID_TOP + r * CELL_H, TFT_BLACK);
    }

    for (size_t i = 0; i < kNumSamples; ++i) {
        int col = (int)(i % COLS);
        int row = (int)(i / COLS);
        int cx = col * CELL_W;
        int cy = GRID_TOP + row * CELL_H;

        if (i == selectedIdx) {
            // Highlight currently selected icon with bold red frame
            epd.drawRect(cx + 2, cy + 2, CELL_W - 4, CELL_H - 4, TFT_RED);
            epd.drawRect(cx + 3, cy + 3, CELL_W - 6, CELL_H - 6, TFT_RED);
            epd.drawRect(cx + 4, cy + 4, CELL_W - 8, CELL_H - 8, TFT_RED);
        }

        // Draw icon scaled cleanly to 104x104 with its distinct lunar phase
        constexpr int ICON_SIZE = 104;
        int ix = cx + (CELL_W - ICON_SIZE) / 2;
        int iy = cy + 6;
        AstroData sampleAstro;
        float phaseFrac = 0.25f;
        if (AstroCalc::compute(makeMockEpoch(i, kSamples[i].isDaytime),
                               WARRENTON_LAT, WARRENTON_LON, sampleAstro)) {
            phaseFrac = sampleAstro.moonPhaseFrac;
        }
        WeatherArt::drawWeatherIcon(epd, ix, iy, ICON_SIZE, kSamples[i].kind, phaseFrac, true);

        // Label underneath
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "%u. %s", (unsigned)(i + 1), kSamples[i].enumName);

        epd.setFreeFont(nullptr);
        epd.setTextFont(2);
        if (epd.textWidth(lbl) > CELL_W - 12) {
            epd.setTextFont(1);
        }
        epd.setTextDatum(BC_DATUM);
        epd.setTextColor((i == selectedIdx) ? TFT_RED : TFT_BLACK, TFT_WHITE);
        epd.drawString(lbl, cx + CELL_W / 2, cy + CELL_H - 5);
    }

    // Footer bar
    epd.fillRect(0, FOOTER_Y, SCREEN_W, 2, TFT_BLACK);
    epd.setFreeFont(nullptr);
    epd.setTextFont(2);
    epd.setTextDatum(MC_DATUM);
    epd.setTextColor(TFT_BLUE, TFT_WHITE);
    epd.drawString("KEY2 (GPIO5): Prev   |   KEY0 (GPIO3): Dashboard View   |   KEY1 (GPIO4): Next",
                   SCREEN_W / 2, FOOTER_Y + 15);

    flushToDisplay(epd, "ALL-12 GRID VIEW");
}

void initButton(ButtonState& btn) {
    rtc_gpio_deinit((gpio_num_t)btn.pin);
    pinMode(btn.pin, INPUT_PULLUP);
    bool reading = digitalRead(btn.pin);
    btn.lastReading  = reading;
    btn.stableState  = reading;
    btn.lastChangeMs = millis();
}

void waitAllButtonsReleased() {
    uint32_t start = millis();
    while ((digitalRead(g_btnPrev.pin) == LOW ||
            digitalRead(g_btnNext.pin) == LOW ||
            digitalRead(g_btnGrid.pin) == LOW) &&
           (millis() - start) < 2000) {
        delay(20);
    }
    uint32_t now = millis();
    for (ButtonState* b : { &g_btnPrev, &g_btnNext, &g_btnGrid }) {
        bool r = digitalRead(b->pin);
        b->lastReading  = r;
        b->stableState  = r;
        b->lastChangeMs = now;
    }
}

// Returns true once on a debounced HIGH -> LOW press edge.
bool pollButtonPressed(ButtonState& btn) {
    bool reading = digitalRead(btn.pin);
    uint32_t now = millis();
    if (reading != btn.lastReading) {
        btn.lastReading  = reading;
        btn.lastChangeMs = now;
    }
    if ((now - btn.lastChangeMs) >= DEBOUNCE_MS && reading != btn.stableState) {
        btn.stableState = reading;
        if (btn.stableState == LOW) {
            return true;
        }
    }
    return false;
}

void printSerialHelp() {
    Serial.println();
    Serial.println("================================================");
    Serial.println("  Warrenton Weather Art QA Demo Mode");
    Serial.println("  Physical Buttons (top edge):");
    Serial.printf("    KEY2 (GPIO %d) = Previous weather graphic\n", PIN_KEY2_BUTTON);
    Serial.printf("    KEY1 (GPIO %d) = Next weather graphic\n", PIN_KEY1_BUTTON);
    Serial.printf("    KEY0 (GPIO %d) = Toggle All-12 Grid / Dashboard\n", PIN_KEY0_BUTTON);
    Serial.println("  Serial Controls:");
    Serial.println("    n/+  Next | p/-  Prev | g  Toggle Grid");
    Serial.println("    1-9  Jump 1..9 | 0  #10 SNOW | w  #11 WINDY | u  #12 UNKNOWN");
    Serial.println("  Icons:");
    for (size_t i = 0; i < kNumSamples; ++i) {
        Serial.printf("    %2u. %-20s (%s)\n", (unsigned)(i + 1),
                      kSamples[i].enumName, kSamples[i].conditionDesc);
    }
    Serial.println("================================================");
}

void renderCurrent(EPaper& epd) {
    if (g_gridMode) {
        renderGridView(epd, g_index);
    } else {
        renderSingleView(epd, g_index);
    }
    waitAllButtonsReleased();
}

} // namespace

void setup(EPaper& epd) {
    Serial.begin(115200);
    delay(400);

    setenv("TZ", TZ_PACIFIC, 1);
    tzset();

    pinMode(PIN_USER_LED, OUTPUT);
    digitalWrite(PIN_USER_LED, LOW); // LED ON during boot + initial render

    initButton(g_btnPrev);
    initButton(g_btnNext);
    initButton(g_btnGrid);

    printSerialHelp();

    Serial.println("[demo] Initializing ePaper...");
    epd.begin();

    g_index = 0;
    g_gridMode = false;
    renderCurrent(epd);
}

void loop(EPaper& epd) {
    bool needsRender = false;

    if (pollButtonPressed(g_btnNext)) {
        g_index = (g_index + 1) % kNumSamples;
        g_gridMode = false;
        Serial.printf("[demo] KEY1 (Next) -> %u/%u %s\n",
                      (unsigned)(g_index + 1), (unsigned)kNumSamples, kSamples[g_index].enumName);
        needsRender = true;
    } else if (pollButtonPressed(g_btnPrev)) {
        g_index = (g_index + kNumSamples - 1) % kNumSamples;
        g_gridMode = false;
        Serial.printf("[demo] KEY2 (Prev) -> %u/%u %s\n",
                      (unsigned)(g_index + 1), (unsigned)kNumSamples, kSamples[g_index].enumName);
        needsRender = true;
    } else if (pollButtonPressed(g_btnGrid)) {
        g_gridMode = !g_gridMode;
        Serial.printf("[demo] KEY0 -> %s\n", g_gridMode ? "ALL-12 GRID" : "SINGLE DASHBOARD");
        needsRender = true;
    }

    while (Serial.available() > 0) {
        char ch = (char)Serial.read();
        if (ch == 'n' || ch == 'N' || ch == '+' || ch == ']') {
            g_index = (g_index + 1) % kNumSamples;
            g_gridMode = false;
            needsRender = true;
        } else if (ch == 'p' || ch == 'P' || ch == '-' || ch == '[') {
            g_index = (g_index + kNumSamples - 1) % kNumSamples;
            g_gridMode = false;
            needsRender = true;
        } else if (ch == 'g' || ch == 'G' || ch == ' ') {
            g_gridMode = !g_gridMode;
            needsRender = true;
        } else if (ch >= '1' && ch <= '9') {
            g_index = (size_t)(ch - '1');
            g_gridMode = false;
            needsRender = true;
        } else if (ch == '0') {
            g_index = 9; // SNOW
            g_gridMode = false;
            needsRender = true;
        } else if (ch == 'w' || ch == 'W') {
            g_index = 10; // WINDY
            g_gridMode = false;
            needsRender = true;
        } else if (ch == 'u' || ch == 'U') {
            g_index = 11; // UNKNOWN
            g_gridMode = false;
            needsRender = true;
        } else if (ch == 'h' || ch == 'H' || ch == '?') {
            printSerialHelp();
        }
    }

    if (needsRender) {
        renderCurrent(epd);
    }

    delay(10);
}

} // namespace WeatherDemo

#endif // WEATHER_DEMO_MODE
