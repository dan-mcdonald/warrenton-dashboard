#include "display_ui.h"
#include "config.h"
#include "weather_art.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace DisplayUI {

namespace {

constexpr int SCREEN_W = 800;
constexpr int SCREEN_H = 480;
constexpr int HEADER_H = 44;
constexpr int DIVIDER_X = 456;
constexpr int TIDE_TOP_Y = 268;
constexpr int FOOTER_Y = 444;

void formatTime12(time_t epoch, char* buf, size_t len, bool compact = false) {
    if (epoch <= 0) {
        strlcpy(buf, "--:--", len);
        return;
    }
    struct tm t = {};
    localtime_r(&epoch, &t);
    int h = t.tm_hour % 12;
    if (h == 0) h = 12;
    if (compact) {
        snprintf(buf, len, "%d:%02d%c", h, t.tm_min, (t.tm_hour < 12) ? 'a' : 'p');
    } else {
        snprintf(buf, len, "%d:%02d %s", h, t.tm_min, (t.tm_hour < 12) ? "AM" : "PM");
    }
}

void formatHeaderDateTime(time_t epoch, char* buf, size_t len) {
    if (epoch <= 0) {
        strlcpy(buf, "Time sync pending", len);
        return;
    }
    struct tm t = {};
    localtime_r(&epoch, &t);
    static const char* kDays[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char* kMonths[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    int h = t.tm_hour % 12;
    if (h == 0) h = 12;
    snprintf(buf, len, "%s %s %d, %d:%02d %s",
             kDays[t.tm_wday % 7], kMonths[t.tm_mon % 12], t.tm_mday,
             h, t.tm_min, (t.tm_hour < 12) ? "AM" : "PM");
}

void drawWifiIcon(EPaper& epd, int x, int y, bool connected, int bars) {
    // High-contrast white badge on the blue header bar
    const int pillW = 42;
    const int pillH = 28;
    epd.fillRoundRect(x, y, pillW, pillH, 5, TFT_WHITE);
    epd.drawRoundRect(x, y, pillW, pillH, 5, TFT_BLACK);

    if (!connected) {
        // Bold red X when offline
        epd.drawLine(x + 13, y + 7, x + 29, y + 21, TFT_RED);
        epd.drawLine(x + 14, y + 7, x + 30, y + 21, TFT_RED);
        epd.drawLine(x + 29, y + 7, x + 13, y + 21, TFT_RED);
        epd.drawLine(x + 30, y + 7, x + 14, y + 21, TFT_RED);
        return;
    }

    // 4 crisp vertical signal bars (heights 5, 9, 13, 17)
    const int baseY = y + pillH - 5;
    for (int i = 0; i < 4; ++i) {
        int bx = x + 7 + i * 8;
        int bh = 5 + i * 4;
        int by = baseY - bh;
        if (i < bars) {
            epd.fillRect(bx, by, 5, bh, TFT_BLACK);
        } else {
            epd.drawRect(bx, by, 5, bh, TFT_BLACK);
        }
    }
}

void drawDegreeText(EPaper& epd, int x, int y, const char* numStr, const GFXfont* font,
                    uint16_t color, bool appendF) {
    epd.setFreeFont(font);
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(color, TFT_WHITE);
    epd.drawString(numStr, x, y);
    int w = epd.textWidth(numStr);
    int r = (font == &FreeSansBold24pt7b) ? 4 : 2;
    int degX = x + w + r + 3;
    int degY = y + r + 3;
    epd.drawCircle(degX, degY, r, color);
    if (r >= 4) {
        epd.drawCircle(degX, degY, r - 1, color);
    }
    if (appendF) {
        if (font == &FreeSansBold24pt7b) {
            epd.setFreeFont(&FreeSansBold12pt7b);
            epd.drawString("F", degX + r + 4, y + 4);
        } else {
            epd.drawString("F", degX + r + 3, y);
        }
    }
}

void drawHeader(EPaper& epd, const DashboardState& state, const RenderStatus& status) {
    epd.fillRect(0, 0, SCREEN_W, HEADER_H, TFT_BLUE);
    epd.fillRect(0, HEADER_H, SCREEN_W, 2, TFT_BLACK);

    // Title
    epd.setFreeFont(&FreeSansBold12pt7b);
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(TFT_WHITE, TFT_BLUE);
    epd.drawString("WARRENTON, OR", 14, 11);

    // Date / Time
    char dtBuf[40];
    formatHeaderDateTime(status.nowEpoch, dtBuf, sizeof(dtBuf));
    epd.setFreeFont(&FreeSansBold9pt7b);
    epd.setTextDatum(TC_DATUM);
    epd.setTextColor(TFT_YELLOW, TFT_BLUE);
    epd.drawString(dtBuf, 365, 14);

    // Next refresh pill
    char nextBuf[20];
    formatTime12(status.nextRefreshEpoch, nextBuf, sizeof(nextBuf), false);
    char pillBuf[32];
    snprintf(pillBuf, sizeof(pillBuf), "Next: %s", nextBuf);

    epd.setFreeFont(nullptr);
    epd.setTextFont(2);
    epd.setTextDatum(TR_DATUM);
    epd.setTextColor(TFT_WHITE, TFT_BLUE);
    epd.drawString(pillBuf, 736, 14);

    // Stale indicator badge if offline or partial failure
    if (!status.wifiConnected || (!status.weatherFresh && state.weather.valid) ||
        (!status.tideFresh && state.tide.valid)) {
        epd.fillRoundRect(515, 11, 66, 22, 4, TFT_YELLOW);
        epd.setTextDatum(MC_DATUM);
        epd.setTextColor(TFT_BLACK, TFT_YELLOW);
        epd.drawString("CACHED", 548, 22);
    }

    drawWifiIcon(epd, 746, 8, status.wifiConnected, status.wifiBars);
}

void drawWeatherPanel(EPaper& epd, const DashboardState& state, const RenderStatus& status) {
    epd.setFreeFont(&FreeSansBold9pt7b);
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(TFT_BLUE, TFT_WHITE);
    epd.drawString("WEATHER", 16, 51);

    const WeatherData& w = state.weather;
    const AstroData& astro = state.astro;

    if (astro.valid && astro.moonPhaseName[0] != '\0') {
        char phaseBuf[32];
        int illumPct = (int)roundf(astro.moonIllumFrac * 100.0f);
        snprintf(phaseBuf, sizeof(phaseBuf), "%s %d%%", astro.moonPhaseName, illumPct);
        epd.setFreeFont(nullptr);
        epd.setTextFont(2);
        epd.setTextDatum(TR_DATUM);
        epd.setTextColor(TFT_BLUE, TFT_WHITE);
        epd.drawString(phaseBuf, DIVIDER_X - 12, 51);
    }

    if (!w.valid) {
        epd.setFreeFont(&FreeSans9pt7b);
        epd.setTextDatum(TL_DATUM);
        epd.setTextColor(TFT_RED, TFT_WHITE);
        epd.drawString("Weather unavailable", 16, 120);
        epd.setFreeFont(nullptr);
        epd.setTextFont(2);
        epd.setTextColor(TFT_BLACK, TFT_WHITE);
        epd.drawString("Check API key & Weather API quota.", 16, 150);
        return;
    }

    if (!status.weatherFresh) {
        epd.setFreeFont(nullptr);
        epd.setTextFont(2);
        epd.setTextDatum(TL_DATUM);
        epd.setTextColor(TFT_RED, TFT_WHITE);
        epd.drawString("(cached)", 114, 51);
    }

    // Large 6-color weather illustration with moon phase overlaid
    float phaseFrac = astro.valid ? astro.moonPhaseFrac : 0.25f;
    WeatherArt::drawWeatherIcon(epd, 16, 78, 176, w.icon, phaseFrac, astro.valid);

    // Right column for weather metrics + sun/moon rise/set
    const int colX = 206;
    const int maxColW = DIVIDER_X - colX - 12;

    // Big temperature
    char tempBuf[16];
    snprintf(tempBuf, sizeof(tempBuf), "%.0f", w.tempF);
    drawDegreeText(epd, colX, 68, tempBuf, &FreeSansBold24pt7b, TFT_BLACK, true);

    // Feels like
    char feelsBuf[24];
    snprintf(feelsBuf, sizeof(feelsBuf), "Feels %.0f", w.feelsLikeF);
    drawDegreeText(epd, colX, 110, feelsBuf, &FreeSans9pt7b, TFT_BLACK, true);

    // Condition description (auto-fit width to stay clear of vertical divider)
    char descBuf[36];
    strlcpy(descBuf, w.conditionDesc, sizeof(descBuf));
    epd.setFreeFont(&FreeSansBold9pt7b);
    if (epd.textWidth(descBuf) > maxColW) {
        epd.setFreeFont(&FreeSans9pt7b);
    }
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(TFT_BLUE, TFT_WHITE);
    epd.drawString(descBuf, colX, 131);

    // High / Low
    char hiBuf[16], loBuf[16];
    snprintf(hiBuf, sizeof(hiBuf), "Hi %.0f", w.highF);
    snprintf(loBuf, sizeof(loBuf), "Lo %.0f", w.lowF);
    drawDegreeText(epd, colX, 152, hiBuf, &FreeSans9pt7b, TFT_RED, false);
    int hiW = epd.textWidth(hiBuf) + 12;
    epd.setTextColor(TFT_BLACK, TFT_WHITE);
    epd.drawString("/", colX + hiW, 152);
    drawDegreeText(epd, colX + hiW + 14, 152, loBuf, &FreeSans9pt7b, TFT_BLUE, false);

    // Wind / RH / Precip section
    epd.drawLine(colX, 173, DIVIDER_X - 14, 173, TFT_BLACK);

    char windBuf[40];
    if (w.gustMph > w.windMph + 3.0f) {
        snprintf(windBuf, sizeof(windBuf), "Wind: %.0f mph %s (G%.0f)", w.windMph, w.windDir, w.gustMph);
    } else {
        snprintf(windBuf, sizeof(windBuf), "Wind: %.0f mph %s", w.windMph, w.windDir);
    }
    epd.setFreeFont(&FreeSans9pt7b);
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(TFT_BLACK, TFT_WHITE);
    epd.drawString(windBuf, colX, 178);

    char rhBuf[40];
    snprintf(rhBuf, sizeof(rhBuf), "RH: %d%%   Precip: %d%%", (int)w.humidityPct, (int)w.precipChancePct);
    epd.setTextColor(TFT_BLUE, TFT_WHITE);
    epd.drawString(rhBuf, colX, 199);

    // Sunrise/Sunset & Moonrise/Moonset section
    epd.drawLine(colX, 220, DIVIDER_X - 14, 220, TFT_BLACK);

    auto drawArrow = [&](int ax, int ay, bool up, uint16_t col) {
        if (up) {
            epd.fillTriangle(ax, ay + 7, ax + 4, ay + 1, ax + 8, ay + 7, col);
        } else {
            epd.fillTriangle(ax, ay + 1, ax + 4, ay + 7, ax + 8, ay + 1, col);
        }
    };

    char srBuf[12] = "--", ssBuf[12] = "--";
    char mrBuf[12] = "--", msBuf[12] = "--";
    if (astro.valid) {
        if (astro.hasSunrise)  formatTime12((time_t)astro.sunriseEpoch,  srBuf, sizeof(srBuf), true);
        if (astro.hasSunset)   formatTime12((time_t)astro.sunsetEpoch,   ssBuf, sizeof(ssBuf), true);
        if (astro.hasMoonrise) formatTime12((time_t)astro.moonriseEpoch, mrBuf, sizeof(mrBuf), true);
        if (astro.hasMoonset)  formatTime12((time_t)astro.moonsetEpoch,  msBuf, sizeof(msBuf), true);
    }

    epd.setFreeFont(nullptr);
    epd.setTextFont(2);
    epd.setTextDatum(TL_DATUM);

    // Row 1: Sun rise / set
    const int sunY = 224;
    epd.fillCircle(colX + 6, sunY + 7, 5, TFT_YELLOW);
    epd.drawCircle(colX + 6, sunY + 7, 5, TFT_RED);
    epd.setTextColor(TFT_BLACK, TFT_WHITE);
    epd.drawString("Sun", colX + 16, sunY);
    drawArrow(colX + 58, sunY + 3, true, TFT_RED);
    epd.drawString(srBuf, colX + 69, sunY);
    drawArrow(colX + 140, sunY + 3, false, TFT_BLUE);
    epd.drawString(ssBuf, colX + 151, sunY);

    // Row 2: Moon rise / set (with "+1 day" tag when an event rolls past midnight)
    const int moonY = 244;
    WeatherArt::drawMoonPhaseDisc(epd, colX + 6, moonY + 7, 5, phaseFrac, TFT_BLUE, TFT_BLACK);
    epd.setTextColor(TFT_BLACK, TFT_WHITE);
    epd.drawString("Moon", colX + 16, moonY);
    drawArrow(colX + 58, moonY + 3, true, TFT_GREEN);
    epd.drawString(mrBuf, colX + 69, moonY);
    int riseEndX = colX + 69 + epd.textWidth(mrBuf);
    if (astro.valid && astro.moonriseNextDay) {
        epd.setTextColor(TFT_RED, TFT_WHITE);
        epd.drawString(" +1 day", riseEndX, moonY);
        riseEndX += epd.textWidth(" +1 day");
    }

    int setArrowX = max(colX + 140, riseEndX + 6);
    drawArrow(setArrowX, moonY + 3, false, TFT_BLUE);
    epd.setTextColor(TFT_BLACK, TFT_WHITE);
    epd.drawString(msBuf, setArrowX + 11, moonY);
    if (astro.valid && astro.moonsetNextDay) {
        int setEndX = setArrowX + 11 + epd.textWidth(msBuf);
        epd.setTextColor(TFT_RED, TFT_WHITE);
        epd.drawString(" +1 day", setEndX, moonY);
    }
}

void drawGasPanel(EPaper& epd, const DashboardState& state, const RenderStatus& status) {
    epd.setFreeFont(&FreeSansBold9pt7b);
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(TFT_BLUE, TFT_WHITE);
    epd.drawString("GAS PRICES", DIVIDER_X + 16, 56);

    // Age label on right
    char ageBuf[28];
    if (state.gas.anyValid && state.gas.lastFetchEpoch > 0 && status.nowEpoch > 0) {
        long ageHrs = (long)(status.nowEpoch - (time_t)state.gas.lastFetchEpoch) / 3600L;
        if (ageHrs <= 1) {
            strlcpy(ageBuf, "Updated <1h ago", sizeof(ageBuf));
        } else {
            snprintf(ageBuf, sizeof(ageBuf), "Updated %ldh ago", ageHrs);
        }
    } else {
        strlcpy(ageBuf, "Warrenton, OR", sizeof(ageBuf));
    }
    epd.setFreeFont(nullptr);
    epd.setTextFont(2);
    epd.setTextDatum(TR_DATUM);
    epd.setTextColor(status.gasFresh ? TFT_GREEN : TFT_BLACK, TFT_WHITE);
    epd.drawString(ageBuf, SCREEN_W - 16, 56);

    const int rowTopY = 82;
    const int rowStep = 58;
    const uint16_t badgeColors[3] = { TFT_BLUE, TFT_RED, TFT_GREEN };

    for (size_t i = 0; i < NUM_PINNED_GAS_STATIONS && i < 3; ++i) {
        int ry = rowTopY + (int)i * rowStep;
        if (i > 0) {
            epd.drawLine(DIVIDER_X + 16, ry - 4, SCREEN_W - 16, ry - 4, TFT_BLACK);
        }

        const GasStationData& st = state.gas.stations[i];
        const char* label = (st.label[0] != '\0') ? st.label : PINNED_GAS_STATIONS[i].label;

        // Numbered badge
        uint16_t bCol = badgeColors[i % 3];
        epd.fillRoundRect(DIVIDER_X + 16, ry + 3, 22, 22, 4, bCol);
        epd.setFreeFont(&FreeSansBold9pt7b);
        epd.setTextDatum(MC_DATUM);
        epd.setTextColor(TFT_WHITE, bCol);
        char idxStr[4];
        snprintf(idxStr, sizeof(idxStr), "%u", (unsigned)(i + 1));
        epd.drawString(idxStr, DIVIDER_X + 27, ry + 14);

        // Station name
        epd.setTextDatum(TL_DATUM);
        epd.setTextColor(TFT_BLACK, TFT_WHITE);
        epd.drawString(label, DIVIDER_X + 46, ry + 5);

        if (!st.valid) {
            epd.setFreeFont(nullptr);
            epd.setTextFont(2);
            epd.setTextDatum(TR_DATUM);
            epd.setTextColor(TFT_RED, TFT_WHITE);
            epd.drawString("Unavailable", SCREEN_W - 16, ry + 7);
            continue;
        }

        // Regular price (primary, right-aligned)
        if (st.hasRegular) {
            char regBuf[20];
            snprintf(regBuf, sizeof(regBuf), "Reg $%.2f", st.regularPrice);
            epd.setFreeFont(&FreeSansBold12pt7b);
            epd.setTextDatum(TR_DATUM);
            epd.setTextColor(TFT_BLACK, TFT_WHITE);
            epd.drawString(regBuf, SCREEN_W - 16, ry + 2);
        }

        // Secondary grades line (Mid / Prem / Diesel)
        char subBuf[64] = "";
        size_t pos = 0;
        if (st.hasMidgrade) {
            pos += snprintf(subBuf + pos, sizeof(subBuf) - pos, "Mid $%.2f  ", st.midgradePrice);
        }
        if (st.hasPremium) {
            pos += snprintf(subBuf + pos, sizeof(subBuf) - pos, "Prem $%.2f  ", st.premiumPrice);
        }
        if (st.hasDiesel) {
            pos += snprintf(subBuf + pos, sizeof(subBuf) - pos, "Dsl $%.2f", st.dieselPrice);
        }
        if (subBuf[0] == '\0') {
            strlcpy(subBuf, "Regular unleaded reported", sizeof(subBuf));
        }

        epd.setFreeFont(nullptr);
        epd.setTextFont(2);
        epd.setTextDatum(TL_DATUM);
        epd.setTextColor(TFT_BLUE, TFT_WHITE);
        epd.drawString(subBuf, DIVIDER_X + 46, ry + 31);
    }
}

// Catmull-Rom cubic interpolation at t in [0, 1] between p1 and p2
float catmullRom(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5f * ((2.0f * p1) +
                   (-p0 + p2) * t +
                   (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

// Evaluates interpolated tide height at `epoch` from hourly points[]
bool sampleTideHeight(const TideData& tide, double epoch, float& outFt) {
    if (tide.numPoints < 2) return false;
    if (epoch <= tide.points[0].epoch) {
        outFt = tide.points[0].heightFt;
        return true;
    }
    if (epoch >= tide.points[tide.numPoints - 1].epoch) {
        outFt = tide.points[tide.numPoints - 1].heightFt;
        return true;
    }

    int idx = 0;
    for (int i = 0; i < (int)tide.numPoints - 1; ++i) {
        if (epoch >= tide.points[i].epoch && epoch <= tide.points[i + 1].epoch) {
            idx = i;
            break;
        }
    }

    double t0 = tide.points[idx].epoch;
    double t1 = tide.points[idx + 1].epoch;
    float frac = (t1 > t0) ? (float)((epoch - t0) / (t1 - t0)) : 0.0f;

    int i0 = max(0, idx - 1);
    int i1 = idx;
    int i2 = min((int)tide.numPoints - 1, idx + 1);
    int i3 = min((int)tide.numPoints - 1, idx + 2);

    outFt = catmullRom(tide.points[i0].heightFt, tide.points[i1].heightFt,
                       tide.points[i2].heightFt, tide.points[i3].heightFt, frac);
    return true;
}

void drawTidePanel(EPaper& epd, const DashboardState& state, const RenderStatus& status) {
    epd.fillRect(0, TIDE_TOP_Y, SCREEN_W, 2, TFT_BLACK);

    // Header line
    epd.setFreeFont(&FreeSansBold9pt7b);
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(TFT_BLUE, TFT_WHITE);
    const char* title = TIDE_APPLY_WARRENTON_OFFSET
        ? "TIDES - Warrenton (TWC0883 adj.) MLLW"
        : "TIDES - Astoria (9439040) MLLW";
    epd.drawString(title, 16, TIDE_TOP_Y + 8);

    const TideData& td = state.tide;
    if (!td.valid) {
        epd.setFreeFont(&FreeSans9pt7b);
        epd.setTextColor(TFT_RED, TFT_WHITE);
        epd.drawString("NOAA tide data unavailable", 16, TIDE_TOP_Y + 70);
        return;
    }

    // Current observed water level + trend
    if (td.hasObserved) {
        const char* trendStr = (td.trend > 0) ? "Rising" : (td.trend < 0 ? "Falling" : "Steady");
        uint16_t trendCol = (td.trend > 0) ? TFT_GREEN : (td.trend < 0 ? TFT_RED : TFT_BLACK);
        char nowBuf[40];
        snprintf(nowBuf, sizeof(nowBuf), "Now: %.1f ft (%s)", td.observedFt, trendStr);
        epd.setFreeFont(&FreeSansBold9pt7b);
        epd.setTextDatum(TR_DATUM);
        epd.setTextColor(trendCol, TFT_WHITE);
        epd.drawString(nowBuf, SCREEN_W - 16, TIDE_TOP_Y + 8);
    }

    // 24-hour rolling window: [now - 3h, now + 21h]
    time_t nowSec = (status.nowEpoch > 0) ? status.nowEpoch : (td.numPoints > 0 ? (time_t)td.points[0].epoch + 3 * 3600 : 0);
    double winStart = (double)(nowSec - 3 * 3600);
    double winEnd   = (double)(nowSec + 21 * 3600);
    double winSpan  = winEnd - winStart;

    const int plotX = 48;
    const int plotY = TIDE_TOP_Y + 36; // 304
    const int plotW = 732;
    const int plotH = 114;             // 304..418

    // Compute min/max in window
    float minH = 99.0f, maxH = -99.0f;
    for (int i = 0; i < (int)td.numPoints; ++i) {
        if (td.points[i].epoch >= winStart - 3600 && td.points[i].epoch <= winEnd + 3600) {
            minH = min(minH, td.points[i].heightFt);
            maxH = max(maxH, td.points[i].heightFt);
        }
    }
    for (int i = 0; i < (int)td.numEvents; ++i) {
        if (td.events[i].epoch >= winStart && td.events[i].epoch <= winEnd) {
            minH = min(minH, td.events[i].heightFt);
            maxH = max(maxH, td.events[i].heightFt);
        }
    }
    if (minH > maxH) {
        minH = -1.0f;
        maxH = 10.0f;
    }

    float yMin = floorf(minH - 0.8f);
    float yMax = ceilf(maxH + 1.2f);
    if (yMax - yMin < 6.0f) yMax = yMin + 6.0f;

    auto valToY = [&](float ft) -> int {
        float norm = (ft - yMin) / (yMax - yMin);
        int py = plotY + plotH - (int)roundf(norm * plotH);
        return constrain(py, plotY, plotY + plotH);
    };
    auto epochToX = [&](double ep) -> int {
        float norm = (float)((ep - winStart) / winSpan);
        return plotX + (int)roundf(norm * plotW);
    };

    // Plot border & horizontal gridlines
    epd.drawRect(plotX, plotY, plotW, plotH, TFT_BLACK);

    int stepFt = ((yMax - yMin) > 10.0f) ? 3 : 2;
    int firstTick = ((int)ceilf(yMin) / stepFt) * stepFt;
    if (firstTick < (int)yMin) firstTick += stepFt;

    epd.setFreeFont(nullptr);
    epd.setTextFont(1);
    epd.setTextDatum(MR_DATUM);
    for (int ft = firstTick; ft <= (int)yMax; ft += stepFt) {
        int gy = valToY((float)ft);
        if (ft == 0) {
            epd.drawLine(plotX + 1, gy, plotX + plotW - 2, gy, TFT_BLACK);
        } else {
            for (int dx = plotX + 4; dx < plotX + plotW - 2; dx += 8) {
                epd.drawPixel(dx, gy, TFT_BLACK);
            }
        }
        char yLbl[8];
        snprintf(yLbl, sizeof(yLbl), "%d'", ft);
        epd.setTextColor(TFT_BLACK, TFT_WHITE);
        epd.drawString(yLbl, plotX - 4, gy);
    }

    // X-axis 4-hour time ticks
    struct tm startTm = {};
    time_t tStartInt = (time_t)winStart;
    localtime_r(&tStartInt, &startTm);
    startTm.tm_min = 0;
    startTm.tm_sec = 0;
    int rem = startTm.tm_hour % 4;
    if (rem != 0) startTm.tm_hour += (4 - rem);
    time_t tickEp = mktime(&startTm);

    epd.setTextDatum(TC_DATUM);
    while ((double)tickEp <= winEnd) {
        if ((double)tickEp >= winStart + 900) {
            int tx = epochToX((double)tickEp);
            epd.drawLine(tx, plotY + plotH - 4, tx, plotY + plotH, TFT_BLACK);
            struct tm tk = {};
            localtime_r(&tickEp, &tk);
            int h12 = tk.tm_hour % 12;
            if (h12 == 0) h12 = 12;
            char xLbl[8];
            snprintf(xLbl, sizeof(xLbl), "%d%c", h12, (tk.tm_hour < 12) ? 'a' : 'p');
            epd.setTextColor(TFT_BLACK, TFT_WHITE);
            epd.drawString(xLbl, tx, plotY + plotH + 4);
        }
        tickEp += 4 * 3600;
    }

    // Draw smooth tide curve (every 2 pixels)
    if (td.numPoints >= 2) {
        int prevX = plotX;
        float h0 = 0.0f;
        sampleTideHeight(td, winStart, h0);
        int prevY = valToY(h0);

        for (int dx = 2; dx <= plotW; dx += 2) {
            double ep = winStart + ((double)dx / plotW) * winSpan;
            float hVal = 0.0f;
            sampleTideHeight(td, ep, hVal);
            int curX = plotX + dx;
            int curY = valToY(hVal);

            // Bold 3px curve in TFT_BLUE
            epd.drawLine(prevX, prevY - 1, curX, curY - 1, TFT_BLUE);
            epd.drawLine(prevX, prevY,     curX, curY,     TFT_BLUE);
            epd.drawLine(prevX, prevY + 1, curX, curY + 1, TFT_BLUE);
            prevX = curX;
            prevY = curY;
        }
    }

    // Draw High/Low markers & labels inside window
    epd.setTextFont(2);
    for (int i = 0; i < (int)td.numEvents; ++i) {
        const TideEvent& ev = td.events[i];
        if ((double)ev.epoch < winStart + 1200 || (double)ev.epoch > winEnd - 1200) continue;

        int ex = epochToX((double)ev.epoch);
        int ey = valToY(ev.heightFt);
        uint16_t mCol = (ev.type == 'H') ? TFT_RED : TFT_GREEN;

        epd.fillCircle(ex, ey, 4, mCol);
        epd.drawCircle(ex, ey, 4, TFT_BLACK);

        char compactT[12];
        formatTime12((time_t)ev.epoch, compactT, sizeof(compactT), true);
        char lbl[24];
        snprintf(lbl, sizeof(lbl), "%s %.1f'", compactT, ev.heightFt);

        int lblX = constrain(ex, plotX + 46, plotX + plotW - 46);
        int lblY = (ev.type == 'H') ? max(plotY + 10, ey - 14) : min(plotY + plotH - 12, ey + 13);
        epd.setTextDatum(MC_DATUM);
        epd.setTextColor(TFT_BLACK, TFT_WHITE);
        epd.drawString(lbl, lblX, lblY);
    }

    // "Now" vertical red marker
    if ((double)nowSec >= winStart && (double)nowSec <= winEnd) {
        int xNow = epochToX((double)nowSec);
        for (int yy = plotY + 2; yy < plotY + plotH - 1; yy += 4) {
            epd.drawLine(xNow, yy, xNow, min(yy + 2, plotY + plotH - 1), TFT_RED);
        }
        float curPred = 0.0f;
        if (sampleTideHeight(td, (double)nowSec, curPred)) {
            int yNow = valToY(curPred);
            epd.fillCircle(xNow, yNow, 5, TFT_RED);
            epd.drawCircle(xNow, yNow, 5, TFT_BLACK);
        }
        epd.fillRoundRect(xNow - 16, plotY + 3, 32, 14, 3, TFT_RED);
        epd.setTextFont(1);
        epd.setTextDatum(MC_DATUM);
        epd.setTextColor(TFT_WHITE, TFT_RED);
        epd.drawString("NOW", xNow, plotY + 10);
    }

    // Footer summary bar: Next High & Next Low
    epd.drawLine(0, FOOTER_Y, SCREEN_W, FOOTER_Y, TFT_BLACK);

    const TideEvent* nextHigh = nullptr;
    const TideEvent* nextLow  = nullptr;
    for (int i = 0; i < (int)td.numEvents; ++i) {
        if ((time_t)td.events[i].epoch >= nowSec) {
            if (td.events[i].type == 'H' && !nextHigh) nextHigh = &td.events[i];
            if (td.events[i].type == 'L' && !nextLow)  nextLow  = &td.events[i];
        }
    }

    epd.setFreeFont(&FreeSansBold9pt7b);
    epd.setTextDatum(TL_DATUM);

    // Next High
    epd.fillCircle(20, FOOTER_Y + 17, 5, TFT_RED);
    char hiText[40];
    if (nextHigh) {
        snprintf(hiText, sizeof(hiText), "Next High: %s (%.1f ft)", nextHigh->timeLabel, nextHigh->heightFt);
    } else {
        strlcpy(hiText, "Next High: --", sizeof(hiText));
    }
    epd.setTextColor(TFT_BLACK, TFT_WHITE);
    epd.drawString(hiText, 32, FOOTER_Y + 9);

    // Next Low
    epd.fillCircle(326, FOOTER_Y + 17, 5, TFT_GREEN);
    char loText[40];
    if (nextLow) {
        snprintf(loText, sizeof(loText), "Next Low: %s (%.1f ft)", nextLow->timeLabel, nextLow->heightFt);
    } else {
        strlcpy(loText, "Next Low: --", sizeof(loText));
    }
    epd.drawString(loText, 338, FOOTER_Y + 9);

    // Right status hint
    char hintBuf[32];
    if (status.batteryPct >= 0) {
        snprintf(hintBuf, sizeof(hintBuf), "Bat %d%% | KEY0: Refresh", status.batteryPct);
    } else {
        strlcpy(hintBuf, "KEY0: Refresh", sizeof(hintBuf));
    }
    epd.setFreeFont(nullptr);
    epd.setTextFont(2);
    epd.setTextDatum(TR_DATUM);
    epd.setTextColor(TFT_BLUE, TFT_WHITE);
    epd.drawString(hintBuf, SCREEN_W - 14, FOOTER_Y + 10);
}

} // namespace

void draw(EPaper& epd, const DashboardState& state, const RenderStatus& status) {
    epd.setTextSize(1);
    epd.fillScreen(TFT_WHITE);

    drawHeader(epd, state, status);

    // Vertical column divider
    epd.fillRect(DIVIDER_X, HEADER_H + 2, 2, TIDE_TOP_Y - (HEADER_H + 2), TFT_BLACK);

    drawWeatherPanel(epd, state, status);
    drawGasPanel(epd, state, status);
    drawTidePanel(epd, state, status);
}

void render(EPaper& epd, const DashboardState& state, const RenderStatus& status) {
    draw(epd, state, status);

    Serial.println("[ui] Calling epd.update() (Spectra 6 ~35s)...");
    Serial.flush();
    uint32_t t0 = millis();
    epd.update();
    Serial.printf("[ui] epd.update() complete in %lu ms\n", (unsigned long)(millis() - t0));
}

void renderErrorScreen(EPaper& epd, const char* title, const char* detail) {
    epd.fillScreen(TFT_WHITE);
    epd.fillRect(0, 0, SCREEN_W, 56, TFT_RED);
    epd.setFreeFont(&FreeSansBold12pt7b);
    epd.setTextDatum(TL_DATUM);
    epd.setTextColor(TFT_WHITE, TFT_RED);
    epd.drawString(title ? title : "Dashboard Error", 20, 16);

    epd.setFreeFont(&FreeSans9pt7b);
    epd.setTextColor(TFT_BLACK, TFT_WHITE);
    epd.drawString(detail ? detail : "Check serial monitor output.", 20, 90);
    epd.update();
}

} // namespace DisplayUI
