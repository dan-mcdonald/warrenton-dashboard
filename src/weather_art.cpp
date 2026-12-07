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

void drawSun(TFT_eSprite& gfx, int cx, int cy, int r, bool withRedTips) {
    // Crisp 8 rays
    int innerR = r + 5;
    int outerR = r + 14;
    for (int i = 0; i < 8; ++i) {
        float ang = i * (PI / 4.0f);
        int x0 = cx + (int)roundf(cosf(ang) * innerR);
        int y0 = cy + (int)roundf(sinf(ang) * innerR);
        int x1 = cx + (int)roundf(cosf(ang) * outerR);
        int y1 = cy + (int)roundf(sinf(ang) * outerR);
        uint16_t rayColor = (withRedTips && (i % 2 == 0)) ? TFT_RED : TFT_YELLOW;
        drawThickLine(gfx, x0, y0, x1, y1, 3, TFT_BLACK);
        drawThickLine(gfx, x0, y0, x1, y1, 2, rayColor);
    }
    gfx.fillCircle(cx, cy, r + 2, TFT_BLACK);
    gfx.fillCircle(cx, cy, r, TFT_YELLOW);
    if (withRedTips) {
        gfx.drawCircle(cx, cy, r - 3, TFT_RED);
    }
}

void drawMoon(TFT_eSprite& gfx, int cx, int cy, int r) {
    // Deep blue night medallion with crisp yellow crescent + stars
    gfx.fillCircle(cx, cy, r + 6, TFT_BLUE);
    gfx.drawCircle(cx, cy, r + 6, TFT_BLACK);
    gfx.fillCircle(cx - 2, cy, r - 2, TFT_YELLOW);
    gfx.fillCircle(cx + r / 3, cy - r / 5, r - 3, TFT_BLUE);

    // Crisp 4-point stars in white/yellow
    auto drawStar = [&](int sx, int sy, int arm, uint16_t col) {
        gfx.drawLine(sx - arm, sy, sx + arm, sy, col);
        gfx.drawLine(sx, sy - arm, sx, sy + arm, col);
    };
    drawStar(cx + r / 2 + 2, cy - r / 2, 4, TFT_YELLOW);
    drawStar(cx + r / 2 - 4, cy + r / 3, 3, TFT_WHITE);
}

void drawCloud(TFT_eSprite& gfx, int x, int y, int w, int h, bool darkStorm) {
    // Geometric 3-lobe cloud with flat base, bold black outline, and blue belly accent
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

    uint16_t fillCol = darkStorm ? TFT_BLUE : TFT_WHITE;
    uint16_t accentCol = darkStorm ? TFT_WHITE : TFT_BLUE;

    // Outer black silhouette (offset +2px)
    gfx.fillCircle(c1x, c1y, r1 + 2, TFT_BLACK);
    gfx.fillCircle(c2x, c2y, r2 + 2, TFT_BLACK);
    gfx.fillCircle(c3x, c3y, r3 + 2, TFT_BLACK);
    gfx.fillRoundRect(x + 2, baseY - 2, w - 4, baseH + 2, baseH / 2, TFT_BLACK);

    // Interior fill
    gfx.fillCircle(c1x, c1y, r1, fillCol);
    gfx.fillCircle(c2x, c2y, r2, fillCol);
    gfx.fillCircle(c3x, c3y, r3, fillCol);
    gfx.fillRoundRect(x + 4, baseY, w - 8, baseH - 2, (baseH - 2) / 2, fillCol);

    // Crisp lower accent stripe for visual depth without dithering
    gfx.fillRoundRect(x + 12, baseY + baseH - 10, w - 24, 5, 2, accentCol);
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
    int x1 = cx + 6, y1 = topY;
    int x2 = cx - 8, y2 = topY + h / 2;
    int x3 = cx + 2, y3 = topY + h / 2;
    int x4 = cx - 10, y4 = topY + h;

    // Black outline
    gfx.fillTriangle(x1 + 2, y1 - 1, x2 - 3, y2 + 2, x3 + 4, y3 + 2, TFT_BLACK);
    gfx.fillTriangle(x3 + 4, y3 - 2, x2 - 2, y2 - 2, x4 - 2, y4 + 2, TFT_BLACK);

    // Bright yellow core + red edge accent
    gfx.fillTriangle(x1, y1, x2, y2, x3, y3, TFT_YELLOW);
    gfx.fillTriangle(x3, y3 - 2, x2 + 3, y2 - 2, x4, y4, TFT_YELLOW);
    gfx.drawLine(x1, y1, x3, y3, TFT_RED);
    gfx.drawLine(x3, y3, x4, y4, TFT_RED);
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

void drawWeatherIcon(TFT_eSprite& gfx, int x, int y, int size, WeatherIconKind kind) {
    const int cx = x + size / 2;
    const int cy = y + size / 2;

    switch (kind) {
        case WeatherIconKind::CLEAR_DAY: {
            drawSun(gfx, cx, cy, size * 24 / 100, true);
            break;
        }
        case WeatherIconKind::CLEAR_NIGHT: {
            drawMoon(gfx, cx, cy, size * 26 / 100);
            break;
        }
        case WeatherIconKind::PARTLY_CLOUDY_DAY: {
            drawSun(gfx, x + size * 34 / 100, y + size * 34 / 100, size * 17 / 100, false);
            drawCloud(gfx, x + size * 18 / 100, y + size * 30 / 100, size * 74 / 100, size * 52 / 100, false);
            break;
        }
        case WeatherIconKind::PARTLY_CLOUDY_NIGHT: {
            drawMoon(gfx, x + size * 34 / 100, y + size * 32 / 100, size * 17 / 100);
            drawCloud(gfx, x + size * 18 / 100, y + size * 32 / 100, size * 74 / 100, size * 52 / 100, false);
            break;
        }
        case WeatherIconKind::CLOUDY: {
            // Back cloud + front cloud
            drawCloud(gfx, x + size * 24 / 100, y + size * 16 / 100, size * 64 / 100, size * 42 / 100, false);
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
            drawRainDrops(gfx, x + size * 12 / 100, y + size * 58 / 100, size * 76 / 100, size * 26 / 100, 3, false);
            drawLightning(gfx, cx, y + size * 52 / 100, size * 42 / 100);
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
            gfx.setTextColor(TFT_BLACK, TFT_WHITE);
            gfx.setTextSize(3);
            gfx.drawString("?", cx - 8, cy - 12);
            break;
        }
    }
}

} // namespace WeatherArt
