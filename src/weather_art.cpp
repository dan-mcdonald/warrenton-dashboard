#include "weather_art.h"
#include <math.h>
#include <string.h>

namespace WeatherArt {

namespace {

bool containsStr(const char* haystack, const char* needle) {
    return haystack && needle && strstr(haystack, needle) != nullptr;
}

// Draws a thick line by offsetting parallel strokes (crisp on 1-bit/4-bit e-paper).
void drawThickLine(TFT_eSprite& gfx, int x0, int y0, int x1, int y1, int thickness, uint16_t color) {
    if (thickness <= 1) {
        gfx.drawLine(x0, y0, x1, y1, color);
        return;
    }
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    int half = thickness / 2;
    for (int i = -half; i <= half; ++i) {
        if (dx >= dy) {
            gfx.drawLine(x0, y0 + i, x1, y1 + i, color);
        } else {
            gfx.drawLine(x0 + i, y0, x1 + i, y1, color);
        }
    }
}

void drawSun(TFT_eSprite& gfx, int cx, int cy, int r) {
    // Cartoony 12-flare compact yellow wavy sun with crisp outer ink outline
    constexpr int kNumRays = 12;
    constexpr int kSteps   = 240;

    const int outlineR   = 2;
    const float rValley  = r * 1.08f;
    const float rPeak    = r * 1.32f;
    const float waveSpan = rPeak - rValley;

    int16_t xs[kSteps];
    int16_t ys[kSteps];

    // 1. Sample wavy-flare polar perimeter and stamp uniform black cartoon outline
    for (int i = 0; i < kSteps; ++i) {
        float th = (2.0f * PI * i) / kSteps;
        float wave = 0.5f + 0.5f * cosf(kNumRays * th);
        float rad = rValley + waveSpan * powf(wave, 1.35f);
        xs[i] = (int16_t)(cx + (int)roundf(rad * cosf(th)));
        ys[i] = (int16_t)(cy + (int)roundf(rad * sinf(th)));
        gfx.fillCircle(xs[i], ys[i], outlineR, TFT_BLACK);
    }

    // 2. Unified solid bright yellow sun + corona (no inner circle outline)
    for (int i = 0; i < kSteps; ++i) {
        int next = (i + 1) % kSteps;
        gfx.fillTriangle(cx, cy, xs[i], ys[i], xs[next], ys[next], TFT_YELLOW);
    }
    gfx.fillCircle(cx, cy, r, TFT_YELLOW);
}

void drawMoonMedallion(TFT_eSprite& gfx, int cx, int cy, int medR, float moonPhaseFrac) {
    // Deep blue circular night sky medallion with crisp black border
    gfx.fillCircle(cx, cy, medR + 2, TFT_BLACK);
    gfx.fillCircle(cx, cy, medR, TFT_BLUE);

    // Phase-accurate moon disc positioned strictly inside the sky medallion
    const int moonR = max(8, (medR * 60) / 100);
    const int mx    = cx - max(2, medR / 10);
    const int my    = cy + max(1, medR / 14);
    drawMoonPhaseDisc(gfx, mx, my, moonR, moonPhaseFrac, TFT_BLACK, TFT_BLACK);

    // Crisp 4-point stars placed strictly inside the blue medallion
    auto drawStar = [&](int sx, int sy, int arm, uint16_t col) {
        gfx.drawLine(sx - arm, sy, sx + arm, sy, col);
        gfx.drawLine(sx, sy - arm, sx, sy + arm, col);
    };
    const int bigArm   = (medR >= 45) ? 5 : 3;
    const int smallArm = (medR >= 45) ? 3 : 2;
    drawStar(cx + (medR * 52) / 100, cy - (medR * 50) / 100, bigArm, TFT_YELLOW);
    drawStar(cx + (medR * 65) / 100, cy - (medR * 12) / 100, smallArm, TFT_WHITE);
    drawStar(cx - (medR * 56) / 100, cy - (medR * 50) / 100, smallArm, TFT_WHITE);
}

void drawMoonOverlayBadge(TFT_eSprite& gfx, int x, int y, int size, float moonPhaseFrac) {
    const int r  = max(10, (size * 11) / 100);
    const int cx = x + size - r - 6;
    const int cy = y + r + 6;
    // Crisp white knockout halo so badge reads cleanly over sun rays, clouds, or rain
    gfx.fillCircle(cx, cy, r + 4, TFT_WHITE);
    drawMoonPhaseDisc(gfx, cx, cy, r, moonPhaseFrac, TFT_BLUE, TFT_BLACK);
}

void drawCloud(TFT_eSprite& gfx, int x, int y, int w, int h, bool blueFill) {
    // Geometric 3-lobe cloud with flat base and bold black outline (no internal stripes)
    int r1 = h * 36 / 100;
    int r2 = h * 46 / 100;
    int r3 = h * 32 / 100;
    int baseH = h * 45 / 100;
    int baseY = y + h - baseH;

    int c1x = x + w * 28 / 100;
    int c1y = y + h - baseH / 2 - r1 * 35 / 100;
    int c2x = x + w * 53 / 100;
    int c2y = y + r2 + 2;
    int c3x = x + w * 76 / 100;
    int c3y = y + h - baseH / 2 - r3 * 25 / 100;

    uint16_t fillCol = blueFill ? TFT_BLUE : TFT_WHITE;

    // Outer black silhouette (offset +2px)
    gfx.fillCircle(c1x, c1y, r1 + 2, TFT_BLACK);
    gfx.fillCircle(c2x, c2y, r2 + 2, TFT_BLACK);
    gfx.fillCircle(c3x, c3y, r3 + 2, TFT_BLACK);
    gfx.fillRoundRect(x + 2, baseY - 2, w - 4, baseH + 2, baseH / 2, TFT_BLACK);

    // Clean solid interior fill
    gfx.fillCircle(c1x, c1y, r1, fillCol);
    gfx.fillCircle(c2x, c2y, r2, fillCol);
    gfx.fillCircle(c3x, c3y, r3, fillCol);
    gfx.fillRoundRect(x + 4, baseY, w - 8, baseH - 2, (baseH - 2) / 2, fillCol);
}

void drawRainDrops(TFT_eSprite& gfx, int x, int y, int w, int h, int count, bool heavy) {
    int spacing = w / (count + 1);
    for (int i = 1; i <= count; ++i) {
        int dx = x + i * spacing;
        int dy = y + ((i % 2 == 0) ? 4 : 0);
        int len = heavy ? (h - 6) : (h / 2 + 2);
        drawThickLine(gfx, dx, dy, dx - 6, dy + len, heavy ? 3 : 2, TFT_BLUE);
        if (heavy) {
            gfx.fillCircle(dx - 6, dy + len, 2, TFT_BLACK);
        }
    }
}

void drawSnowflakes(TFT_eSprite& gfx, int x, int y, int w, int h) {
    int positions[3] = { x + w / 4, x + w / 2, x + (w * 3) / 4 };
    int yOffsets[3]  = { y + 8, y + h / 2 + 2, y + 10 };
    for (int i = 0; i < 3; ++i) {
        int sx = positions[i];
        int sy = yOffsets[i];
        int r = 7;
        drawThickLine(gfx, sx - r, sy, sx + r, sy, 2, TFT_BLUE);
        drawThickLine(gfx, sx, sy - r, sx, sy + r, 2, TFT_BLUE);
        gfx.drawLine(sx - 5, sy - 5, sx + 5, sy + 5, TFT_BLACK);
        gfx.drawLine(sx - 5, sy + 5, sx + 5, sy - 5, TFT_BLACK);
        gfx.fillCircle(sx, sy, 2, TFT_BLUE);
    }
}

void drawLightning(TFT_eSprite& gfx, int cx, int topY, int h) {
    // Classic 7-vertex zigzag lightning bolt scaled proportionally to height `h`
    const int ax = cx;
    const int ay = topY;
    const int bx = cx + (int)roundf(0.28f * h);
    const int by = topY;
    const int cxIn = cx + (int)roundf(0.04f * h);
    const int cyIn = topY + (int)roundf(0.38f * h);
    const int dx = cx + (int)roundf(0.34f * h);
    const int dy = cyIn;
    const int gx = cx - (int)roundf(0.24f * h);
    const int gy = topY + h;
    const int fx = cx - (int)roundf(0.04f * h);
    const int fy = topY + (int)roundf(0.54f * h);
    const int ex = cx - (int)roundf(0.34f * h);
    const int ey = fy;

    const int pts[7][2] = {
        { ax, ay }, { bx, by }, { cxIn, cyIn }, { dx, dy },
        { gx, gy }, { fx, fy }, { ex, ey }
    };

    // Bold uniform black cartoon outline along all 7 perimeter edges
    const int outlineR = (h >= 55) ? 3 : 2;
    for (int i = 0; i < 7; ++i) {
        int x0 = pts[i][0], y0 = pts[i][1];
        int x1 = pts[(i + 1) % 7][0], y1 = pts[(i + 1) % 7][1];
        int steps = max(abs(x1 - x0), abs(y1 - y0));
        if (steps < 1) steps = 1;
        for (int s = 0; s <= steps; ++s) {
            int px = x0 + ((x1 - x0) * s) / steps;
            int py = y0 + ((y1 - y0) * s) / steps;
            gfx.fillCircle(px, py, outlineR, TFT_BLACK);
        }
    }

    // Solid bright yellow zigzag core (5-triangle exact decomposition)
    gfx.fillTriangle(ax, ay, bx, by, cxIn, cyIn, TFT_YELLOW);
    gfx.fillTriangle(ax, ay, cxIn, cyIn, ex, ey, TFT_YELLOW);
    gfx.fillTriangle(cxIn, cyIn, fx, fy, ex, ey, TFT_YELLOW);
    gfx.fillTriangle(cxIn, cyIn, dx, dy, gx, gy, TFT_YELLOW);
    gfx.fillTriangle(cxIn, cyIn, gx, gy, fx, fy, TFT_YELLOW);
}

} // namespace

WeatherIconKind classifyCondition(const char* conditionType, bool isDaytime) {
    if (!conditionType || conditionType[0] == '\0') {
        return WeatherIconKind::UNKNOWN;
    }

    if (containsStr(conditionType, "THUNDER")) {
        return WeatherIconKind::THUNDERSTORM;
    }
    if (containsStr(conditionType, "SNOW") || containsStr(conditionType, "BLIZZARD") ||
        containsStr(conditionType, "SLEET") || containsStr(conditionType, "HAIL")) {
        return WeatherIconKind::SNOW;
    }
    if (containsStr(conditionType, "HEAVY_RAIN") || containsStr(conditionType, "HEAVY_SHOWERS") ||
        containsStr(conditionType, "MODERATE_TO_HEAVY_RAIN") || containsStr(conditionType, "PERIODICALLY_HEAVY") ||
        containsStr(conditionType, "WIND_AND_RAIN")) {
        return WeatherIconKind::HEAVY_RAIN;
    }
    if (containsStr(conditionType, "RAIN") || containsStr(conditionType, "SHOWER") ||
        containsStr(conditionType, "DRIZZLE")) {
        return WeatherIconKind::LIGHT_RAIN;
    }
    if (containsStr(conditionType, "FOG") || containsStr(conditionType, "MIST") ||
        containsStr(conditionType, "HAZE") || containsStr(conditionType, "SMOKE")) {
        return WeatherIconKind::FOG;
    }
    if (containsStr(conditionType, "WIND")) {
        return WeatherIconKind::WINDY;
    }
    if (strcmp(conditionType, "CLOUDY") == 0 || strcmp(conditionType, "MOSTLY_CLOUDY") == 0 ||
        strcmp(conditionType, "OVERCAST") == 0) {
        return WeatherIconKind::CLOUDY;
    }
    if (containsStr(conditionType, "PARTLY_CLOUDY") || strcmp(conditionType, "MOSTLY_CLEAR") == 0) {
        return isDaytime ? WeatherIconKind::PARTLY_CLOUDY_DAY : WeatherIconKind::PARTLY_CLOUDY_NIGHT;
    }
    if (strcmp(conditionType, "CLEAR") == 0 || strcmp(conditionType, "SUNNY") == 0) {
        return isDaytime ? WeatherIconKind::CLEAR_DAY : WeatherIconKind::CLEAR_NIGHT;
    }

    return WeatherIconKind::UNKNOWN;
}

void drawMoonPhaseDisc(TFT_eSprite& gfx, int cx, int cy, int r, float moonPhaseFrac,
                       uint16_t darkColor, uint16_t rimColor) {
    if (r < 2) return;

    // Normalize phase fraction into [0, 1)
    float p = fmodf(moonPhaseFrac, 1.0f);
    if (p < 0.0f) p += 1.0f;

    // Base unlit sphere
    gfx.fillCircle(cx, cy, r, darkColor);

    // Northern Hemisphere exact scanline illumination clipped strictly inside radius `r`
    // Waxing (0..0.5): lit on RIGHT [cos(2*pi*p)*xe, +xe]
    // Waning (0.5..1): lit on LEFT  [-xe, -cos(2*pi*p)*xe]
    const float cosP = cosf(2.0f * PI * p);
    const float r2   = (float)(r * r);
    for (int dy = -r; dy <= r; ++dy) {
        float inside = r2 - (float)(dy * dy);
        if (inside < 0.0f) continue;
        float xe = sqrtf(inside);
        float x0, x1;
        if (p < 0.5f) {
            x0 = cosP * xe;
            x1 = xe;
        } else {
            x0 = -xe;
            x1 = -cosP * xe;
        }
        if (x1 - x0 >= 0.5f) {
            int ix0 = cx + (int)roundf(x0);
            int ix1 = cx + (int)roundf(x1);
            if (ix1 >= ix0) {
                gfx.drawFastHLine(ix0, cy + dy, ix1 - ix0 + 1, TFT_YELLOW);
            }
        }
    }

    // Crisp circular rim
    gfx.drawCircle(cx, cy, r, rimColor);
    gfx.drawCircle(cx, cy, r + 1, rimColor);
}

void drawWeatherIcon(TFT_eSprite& gfx, int x, int y, int size, WeatherIconKind kind,
                     float moonPhaseFrac, bool showMoonOverlay) {
    const int cx = x + size / 2;
    const int cy = y + size / 2;

    switch (kind) {
        case WeatherIconKind::CLEAR_DAY: {
            drawSun(gfx, cx, cy, size * 28 / 100);
            break;
        }
        case WeatherIconKind::CLEAR_NIGHT: {
            drawMoonMedallion(gfx, cx, cy, size * 40 / 100, moonPhaseFrac);
            break;
        }
        case WeatherIconKind::PARTLY_CLOUDY_DAY: {
            drawSun(gfx, x + size * 34 / 100, y + size * 34 / 100, size * 20 / 100);
            drawCloud(gfx, x + size * 18 / 100, y + size * 30 / 100, size * 74 / 100, size * 52 / 100, false);
            break;
        }
        case WeatherIconKind::PARTLY_CLOUDY_NIGHT: {
            drawMoonMedallion(gfx, x + size * 34 / 100, y + size * 32 / 100, size * 26 / 100, moonPhaseFrac);
            drawCloud(gfx, x + size * 18 / 100, y + size * 34 / 100, size * 74 / 100, size * 52 / 100, false);
            break;
        }
        case WeatherIconKind::CLOUDY: {
            // Secondary blue-tinted back cloud + crisp white foreground cloud
            drawCloud(gfx, x + size * 24 / 100, y + size * 16 / 100, size * 64 / 100, size * 42 / 100, true);
            drawCloud(gfx, x + size * 8 / 100,  y + size * 34 / 100, size * 78 / 100, size * 50 / 100, false);
            break;
        }
        case WeatherIconKind::LIGHT_RAIN: {
            drawCloud(gfx, x + size * 10 / 100, y + size * 12 / 100, size * 80 / 100, size * 50 / 100, false);
            drawRainDrops(gfx, x + size * 16 / 100, y + size * 66 / 100, size * 68 / 100, size * 26 / 100, 4, false);
            break;
        }
        case WeatherIconKind::HEAVY_RAIN: {
            drawCloud(gfx, x + size * 10 / 100, y + size * 10 / 100, size * 80 / 100, size * 48 / 100, true);
            drawRainDrops(gfx, x + size * 14 / 100, y + size * 62 / 100, size * 72 / 100, size * 32 / 100, 5, true);
            break;
        }
        case WeatherIconKind::THUNDERSTORM: {
            drawCloud(gfx, x + size * 10 / 100, y + size * 8 / 100, size * 80 / 100, size * 46 / 100, true);
            // Flanking rain streaks positioned cleanly outside the central zigzag bolt
            int rainY = y + size * 58 / 100;
            int rainLen = size * 15 / 100;
            drawThickLine(gfx, x + size * 22 / 100, rainY, x + size * 22 / 100 - 5, rainY + rainLen, 2, TFT_BLUE);
            drawThickLine(gfx, x + size * 80 / 100, rainY, x + size * 80 / 100 - 5, rainY + rainLen, 2, TFT_BLUE);
            drawLightning(gfx, cx, y + size * 46 / 100, size * 48 / 100);
            break;
        }
        case WeatherIconKind::FOG: {
            // Sun peeking above coastal mist bars + green horizon bar
            gfx.fillCircle(cx, y + size * 34 / 100, size * 16 / 100, TFT_YELLOW);
            gfx.drawCircle(cx, y + size * 34 / 100, size * 16 / 100, TFT_BLACK);
            gfx.fillRect(x + 8, y + size * 38 / 100, size - 16, size * 50 / 100, TFT_WHITE);

            const int barX = x + 12;
            const int barW = size - 24;
            const int barsY[4] = {
                y + size * 42 / 100,
                y + size * 55 / 100,
                y + size * 68 / 100,
                y + size * 81 / 100
            };
            const uint16_t cols[4] = { TFT_BLACK, TFT_BLUE, TFT_BLACK, TFT_GREEN };
            for (int i = 0; i < 4; ++i) {
                int inset = (i % 2) * 8;
                gfx.fillRoundRect(barX + inset, barsY[i], barW - inset * 2, 5, 2, cols[i]);
            }
            break;
        }
        case WeatherIconKind::SNOW: {
            drawCloud(gfx, x + size * 10 / 100, y + size * 12 / 100, size * 80 / 100, size * 48 / 100, false);
            drawSnowflakes(gfx, x + size * 12 / 100, y + size * 62 / 100, size * 76 / 100, size * 28 / 100);
            break;
        }
        case WeatherIconKind::WINDY: {
            // Three bold aerodynamic wind gusts with curl tips
            const int ys[3] = { y + size * 30 / 100, y + size * 50 / 100, y + size * 70 / 100 };
            const uint16_t cols[3] = { TFT_BLUE, TFT_BLACK, TFT_GREEN };
            const int lens[3] = { size * 64 / 100, size * 78 / 100, size * 56 / 100 };
            for (int i = 0; i < 3; ++i) {
                int xStart = x + 10 + (i == 2 ? 10 : 0);
                int xEnd = xStart + lens[i];
                drawThickLine(gfx, xStart, ys[i], xEnd, ys[i], 3, cols[i]);
                int curlY = ys[i] + (i == 2 ? 8 : -8);
                gfx.drawCircle(xEnd, curlY, 8, cols[i]);
                gfx.drawCircle(xEnd, curlY, 7, cols[i]);
                // Mask inner side of curl to open the swirl cleanly
                gfx.fillRect(xEnd - 9, curlY - 3, 6, 7, TFT_WHITE);
            }
            break;
        }
        case WeatherIconKind::UNKNOWN:
        default: {
            gfx.drawCircle(cx, cy, size * 30 / 100, TFT_BLACK);
            gfx.drawCircle(cx, cy, size * 28 / 100, TFT_BLUE);
            gfx.setFreeFont(nullptr);
            gfx.setTextFont(1);
            gfx.setTextDatum(MC_DATUM);
            gfx.setTextColor(TFT_BLACK, TFT_WHITE);
            gfx.setTextSize(3);
            gfx.drawString("?", cx, cy);
            gfx.setTextSize(1);
            break;
        }
    }

    // Overlay the moon in its current phase on top of non-moon weather icons
    if (showMoonOverlay &&
        kind != WeatherIconKind::CLEAR_NIGHT &&
        kind != WeatherIconKind::PARTLY_CLOUDY_NIGHT) {
        drawMoonOverlayBadge(gfx, x, y, size, moonPhaseFrac);
    }
}

} // namespace WeatherArt
