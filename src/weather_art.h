#pragma once

#include <TFT_eSPI.h>
#include "dashboard_data.h"

namespace WeatherArt {

// Maps a Google Weather API weatherCondition.type string + isDaytime to our custom icon enum.
WeatherIconKind classifyCondition(const char* conditionType, bool isDaytime);

// Draws a crisp 6-color Spectra 6 weather illustration centered in (x, y, size, size).
// Designed strictly around TFT_BLACK, TFT_WHITE, TFT_RED, TFT_YELLOW, TFT_BLUE, TFT_GREEN
// with zero dithering or intermediate grays.
void drawWeatherIcon(TFT_eSprite& gfx, int x, int y, int size, WeatherIconKind kind);

} // namespace WeatherArt
