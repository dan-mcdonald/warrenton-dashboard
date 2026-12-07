#pragma once

#include <time.h>
#include "dashboard_data.h"

namespace GasClient {

// Fetches fuelOptions for pinned Warrenton gas stations via Google Places API (New).
// Updates `out` in-place while preserving cached station data if individual lookups fail.
bool fetch(const char* apiKey, time_t nowEpoch, GasData& out);

} // namespace GasClient
