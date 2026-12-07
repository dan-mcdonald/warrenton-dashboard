#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <time.h>

#include "config.h"
#include "dashboard_data.h"
#include "display_ui.h"
#ifdef WEATHER_DEMO_MODE
  #include "weather_demo.h"
#else
  #include "astro_calc.h"
  #include "gas_client.h"
  #include "tide_client.h"
  #include "weather_client.h"
#endif

#if __has_include("secrets.h")
  #include "secrets.h"
  #define HAS_SECRETS 1
#else
  #include "secrets.example.h"
  #define HAS_SECRETS 0
#endif

#ifndef EPAPER_ENABLE
#error "EPAPER_ENABLE must be defined via BOARD_SCREEN_COMBO=521 in include/driver.h"
#endif

RTC_DATA_ATTR DashboardState g_state;
EPaper epd;

#ifdef WEATHER_DEMO_MODE

void setup() {
    WeatherDemo::setup(epd);
}

void loop() {
    WeatherDemo::loop(epd);
}

#else

namespace {

constexpr time_t MIN_VALID_EPOCH = 1700000000; // Nov 2023 sanity threshold

bool secretsConfigured() {
#if HAS_SECRETS
    return strcmp(WIFI_SSID, "YOUR_WIFI_SSID") != 0 &&
           strlen(WIFI_SSID) > 0 &&
           strcmp(GOOGLE_MAPS_API_KEY, "YOUR_GOOGLE_CLOUD_API_KEY") != 0 &&
           strlen(GOOGLE_MAPS_API_KEY) > 0;
#else
    return false;
#endif
}

int readBatteryPercent() {
    pinMode(PIN_BAT_EN, OUTPUT);
    digitalWrite(PIN_BAT_EN, HIGH);
    delay(10);
    uint32_t mv = analogReadMilliVolts(PIN_BAT_ADC) * 2;
    digitalWrite(PIN_BAT_EN, LOW);

    if (mv < 2500 || mv > 4500) {
        return -1;
    }
    int pct = (int)roundf(((float)mv - 3300.0f) / (4200.0f - 3300.0f) * 100.0f);
    return constrain(pct, 0, 100);
}

bool isQuietHours(time_t nowEpoch) {
    struct tm t = {};
    localtime_r(&nowEpoch, &t);
    if (t.tm_hour < ACTIVE_HOUR_START) return true;
    if (t.tm_hour > ACTIVE_HOUR_END) return true;
    // Allow the 8:00 PM (20:00) refresh window up to 20:10; after that enter quiet hours.
    if (t.tm_hour == ACTIVE_HOUR_END && t.tm_min > 10) return true;
    return false;
}

time_t computeNextActiveWake(time_t nowEpoch) {
    struct tm t = {};
    localtime_r(&nowEpoch, &t);

    // If before 5:00 AM today, wake at 5:00 AM today
    if (t.tm_hour < ACTIVE_HOUR_START) {
        t.tm_hour = ACTIVE_HOUR_START;
        t.tm_min = 0;
        t.tm_sec = 0;
        return mktime(&t);
    }

    // If at or past 8:00 PM today, sleep straight through until 5:00 AM tomorrow
    if (t.tm_hour >= ACTIVE_HOUR_END) {
        t.tm_mday += 1;
        t.tm_hour = ACTIVE_HOUR_START;
        t.tm_min = 0;
        t.tm_sec = 0;
        t.tm_isdst = -1;
        return mktime(&t);
    }

    // Otherwise align to the next hour (:00) at least 15 minutes from now
    struct tm nextTm = t;
    nextTm.tm_hour += 1;
    nextTm.tm_min = 0;
    nextTm.tm_sec = 0;
    nextTm.tm_isdst = -1;
    time_t nextHour = mktime(&nextTm);

    if (nextHour - nowEpoch < 15 * 60) {
        nextTm.tm_hour += 1;
        nextTm.tm_isdst = -1;
        nextHour = mktime(&nextTm);
    }

    // Clamp to quiet hours boundary: if nextHour > ACTIVE_HOUR_END, jump to tomorrow 5:00 AM
    struct tm checkTm = {};
    localtime_r(&nextHour, &checkTm);
    if (checkTm.tm_hour > ACTIVE_HOUR_END) {
        checkTm = t;
        checkTm.tm_mday += 1;
        checkTm.tm_hour = ACTIVE_HOUR_START;
        checkTm.tm_min = 0;
        checkTm.tm_sec = 0;
        checkTm.tm_isdst = -1;
        return mktime(&checkTm);
    }

    return nextHour;
}

int rssiToBars(int rssi) {
    if (rssi >= -60) return 4;
    if (rssi >= -70) return 3;
    if (rssi >= -80) return 2;
    return 1;
}

bool connectWifi(uint32_t timeoutMs = 15000) {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    Serial.printf("[wifi] Connecting to %s", WIFI_SSID);
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
        delay(250);
        Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("[wifi] Connected, IP=%s, RSSI=%d dBm\n",
                      WiFi.localIP().toString().c_str(), WiFi.RSSI());
        return true;
    }
    Serial.println("[wifi] Connection failed");
    return false;
}

bool syncNtpTime(uint32_t timeoutMs = 10000) {
    configTzTime(TZ_PACIFIC, NTP_SERVER_1, NTP_SERVER_2);
    Serial.print("[ntp] Syncing Pacific time");
    uint32_t start = millis();
    time_t now = time(nullptr);
    while (now < MIN_VALID_EPOCH && (millis() - start) < timeoutMs) {
        delay(200);
        Serial.print(".");
        now = time(nullptr);
    }
    Serial.println();

    if (now >= MIN_VALID_EPOCH) {
        struct tm t = {};
        localtime_r(&now, &t);
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S %Z", &t);
        Serial.printf("[ntp] Synced: %s (epoch %ld)\n", buf, (long)now);
        return true;
    }
    Serial.println("[ntp] Sync timed out");
    return false;
}

void enterDeepSleep(time_t nowEpoch, time_t nextWakeEpoch) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);

    // Ensure USER LED is off during sleep
    digitalWrite(PIN_USER_LED, HIGH);

    // Wait briefly if KEY0 is currently held down so ext0 doesn't re-fire immediately
    pinMode(PIN_KEY0_BUTTON, INPUT_PULLUP);
    uint32_t waitStart = millis();
    while (digitalRead(PIN_KEY0_BUTTON) == LOW && (millis() - waitStart) < 2000) {
        delay(20);
    }

    // Configure RTC pullup and ext0 wake on KEY0 (GPIO 3, active-LOW)
    rtc_gpio_init((gpio_num_t)PIN_KEY0_BUTTON);
    rtc_gpio_set_direction((gpio_num_t)PIN_KEY0_BUTTON, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en((gpio_num_t)PIN_KEY0_BUTTON);
    rtc_gpio_pulldown_dis((gpio_num_t)PIN_KEY0_BUTTON);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_KEY0_BUTTON, 0);

    int64_t sleepSec = (nextWakeEpoch > nowEpoch)
        ? (int64_t)(nextWakeEpoch - nowEpoch)
        : (int64_t)(REFRESH_INTERVAL_MINUTES * 60);
    if (sleepSec < 60) sleepSec = 60;

    esp_sleep_enable_timer_wakeup((uint64_t)sleepSec * 1000000ULL);

    Serial.printf("[sleep] Entering deep sleep for %lld s (%lld min). KEY0=GPIO%d armed.\n",
                  (long long)sleepSec, (long long)(sleepSec / 60), PIN_KEY0_BUTTON);
    Serial.flush();
    esp_deep_sleep_start();
}

} // namespace

void setup() {
    Serial.begin(115200);
    delay(400);

    // Always apply Pacific TZ so RTC epoch formats properly across deep sleep
    setenv("TZ", TZ_PACIFIC, 1);
    tzset();

    pinMode(PIN_USER_LED, OUTPUT);
    digitalWrite(PIN_USER_LED, LOW); // LED ON while awake
    pinMode(PIN_KEY0_BUTTON, INPUT_PULLUP);

    if (g_state.magic != DASHBOARD_RTC_MAGIC) {
        memset(&g_state, 0, sizeof(g_state));
        g_state.magic = DASHBOARD_RTC_MAGIC;
    }
    g_state.bootCount++;

    esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
    bool manualWake = (wakeCause == ESP_SLEEP_WAKEUP_EXT0 ||
                       wakeCause == ESP_SLEEP_WAKEUP_UNDEFINED);

    Serial.println();
    Serial.println("================================================");
    Serial.printf("  Warrenton Dashboard | Boot #%lu | Cause=%d (%s)\n",
                  (unsigned long)g_state.bootCount, (int)wakeCause,
                  manualWake ? "MANUAL/COLD" : "TIMER");
    Serial.printf("  Heap=%lu KB | PSRAM=%lu/%lu KB\n",
                  (unsigned long)(ESP.getFreeHeap() / 1024),
                  (unsigned long)(ESP.getFreePsram() / 1024),
                  (unsigned long)(ESP.getPsramSize() / 1024));
    Serial.println("================================================");

    // De-initialize RTC hold on GPIO3 if returning from deep sleep
    rtc_gpio_deinit((gpio_num_t)PIN_KEY0_BUTTON);
    pinMode(PIN_KEY0_BUTTON, INPUT_PULLUP);

    if (!secretsConfigured()) {
        Serial.println("[cfg] secrets.h missing or still has template values!");
        epd.begin();
        DisplayUI::renderErrorScreen(epd,
            "Wi-Fi & API Key Setup Required",
            "Copy include/secrets.example.h to include/secrets.h and re-flash.");
        time_t now = time(nullptr);
        enterDeepSleep(now, now + 3600);
        return;
    }

    // Check overnight quiet hours before bringing up Wi-Fi or refreshing display
    time_t nowEpoch = time(nullptr);
    if (!manualWake && nowEpoch >= MIN_VALID_EPOCH && isQuietHours(nowEpoch)) {
        struct tm t = {};
        localtime_r(&nowEpoch, &t);
        time_t wakeEpoch = computeNextActiveWake(nowEpoch);
        Serial.printf("[quiet] Local time %02d:%02d is in overnight quiet hours (%02d:00-%02d:00). "
                      "Skipping API calls & screen refresh.\n",
                      t.tm_hour, t.tm_min, ACTIVE_HOUR_END, ACTIVE_HOUR_START);
        enterDeepSleep(nowEpoch, wakeEpoch);
        return;
    }

    int batPct = readBatteryPercent();
    Serial.printf("[sys] Battery: %d%%\n", batPct);

    bool wifiOk = connectWifi();
    int wifiBars = wifiOk ? rssiToBars(WiFi.RSSI()) : 0;
    if (wifiOk) {
        syncNtpTime();
    }
    nowEpoch = time(nullptr);

    // Compute sunrise/sunset/moonrise/moonset/phase offline from local time
    if (nowEpoch >= MIN_VALID_EPOCH) {
        if (AstroCalc::compute(nowEpoch, WARRENTON_LAT, WARRENTON_LON, g_state.astro)) {
            Serial.printf("[astro] Moon: %s (%.0f%%, phase=%.3f)\n",
                          g_state.astro.moonPhaseName,
                          g_state.astro.moonIllumFrac * 100.0f,
                          g_state.astro.moonPhaseFrac);
        }
    }

    // If cold boot happened during overnight quiet hours and it wasn't KEY0, wait —
    // on cold boot we still want to show the dashboard once so the screen isn't blank!
    // Only timer wakes during quiet hours skip the refresh.

    bool weatherFresh = false;
    bool tideFresh = false;
    bool gasFresh = false;

    if (wifiOk) {
        weatherFresh = WeatherClient::fetch(GOOGLE_MAPS_API_KEY, g_state.weather);

        if (nowEpoch >= MIN_VALID_EPOCH) {
            tideFresh = TideClient::fetch(nowEpoch, g_state.tide);

            // Fetch gas once every 24h, or immediately on KEY0 / if never fetched
            bool gasDue = !g_state.gas.anyValid ||
                          (wakeCause == ESP_SLEEP_WAKEUP_EXT0) ||
                          (nowEpoch - (time_t)g_state.gas.lastFetchEpoch >= (time_t)GAS_REFRESH_INTERVAL_SECONDS);
            if (gasDue) {
                gasFresh = GasClient::fetch(GOOGLE_MAPS_API_KEY, nowEpoch, g_state.gas);
            } else {
                Serial.printf("[gas] Using RTC cache (age %ld min)\n",
                              (long)((nowEpoch - (time_t)g_state.gas.lastFetchEpoch) / 60));
            }
        } else {
            Serial.println("[main] Skipping Tide/Gas fetch because NTP time is not synced");
        }

        if (weatherFresh || tideFresh || gasFresh) {
            g_state.lastRefreshEpoch = (uint32_t)nowEpoch;
        }
    }

    time_t nextWakeEpoch = (nowEpoch >= MIN_VALID_EPOCH)
        ? computeNextActiveWake(nowEpoch)
        : (nowEpoch + REFRESH_INTERVAL_MINUTES * 60);

    RenderStatus status = {};
    status.nowEpoch         = nowEpoch;
    status.nextRefreshEpoch = nextWakeEpoch;
    status.wifiConnected    = wifiOk;
    status.wifiBars         = wifiBars;
    status.weatherFresh     = weatherFresh;
    status.tideFresh        = tideFresh;
    status.gasFresh         = gasFresh;
    status.batteryPct       = batPct;

    Serial.println("[epd] Initializing ePaper & rendering dashboard...");
    epd.begin();
    DisplayUI::render(epd, g_state, status);

    enterDeepSleep(nowEpoch, nextWakeEpoch);
}

void loop() {
    // Unreachable when deep sleep succeeds
    delay(1000);
}

#endif // WEATHER_DEMO_MODE
