#pragma once

#include "dashboard_data.h"

namespace WeatherClient {

// Fetches current conditions + 1-day forecast from Google Maps Platform Weather API
// for Warrenton, OR. Updates `out` in-place while preserving prior valid fields on partial failure.
// Returns true if current conditions were fetched successfully.
bool fetch(const char* apiKey, WeatherData& out);

} // namespace WeatherClient
