#pragma once

#include <time.h>
#include "dashboard_data.h"

namespace TideClient {

// Fetches NOAA CO-OPS 9439040 (Astoria, OR) high/low predictions, hourly curve,
// and latest observed water level. Requires synced local system time (`nowEpoch`).
bool fetch(time_t nowEpoch, TideData& out);

} // namespace TideClient
