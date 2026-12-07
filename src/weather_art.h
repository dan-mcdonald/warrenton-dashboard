#pragma once

#include <TFT_eSPI.h>
#include "dashboard_data.h"

namespace WeatherArt {

// Maps a Google Weather API weatherCondition.type string + isDaytime to our custom icon enum.
WeatherIconKind classifyCondition(const char* conditionType, bool isDaytime);

// Draws a crisp 6-color Spectra 6 weather illustration centered in (x, y, size, size).
// Designed strictly around TFT_BLACK, TFT_WHITE, TFT_RED, TFT_YELLOW, TFT_BLUE, TFT_GREEN
// with zero dithering or intermediate grays.
// `moonPhaseFrac` is in [0.0, 1.0): 0.0=New, 0.25=First Quarter, 0.5=Full, 0.75=Last Quarter.
// When `showMoonOverlay` is true, non-moon icons get a crisp moon-phase badge overlaid in the top-right.
void drawWeatherIcon(TFT_eSprite& gfx, int x, int y, int size, WeatherIconKind kind,
                     float moonPhaseFrac = 0.25f, bool showMoonOverlay = true);

// Draws a standalone circular moon-phase disc centered at (cx, cy) with radius `r`.
void drawMoonPhaseDisc(TFT_eSprite& gfx, int cx, int cy, int r, float moonPhaseFrac,
                       uint16_t darkColor = TFT_BLUE, uint16_t rimColor = TFT_BLACK);

} // namespace WeatherArt
