#pragma once

#include <time.h>
#include "dashboard_data.h"

namespace AstroCalc {

// Computes local sunrise/sunset (NOAA Solar Calculation), moon phase & illumination
// (Jean Meeus Ch. 47-48), and local moonrise/moonset (Meeus / Montenbruck-Pfleger
// lunar position with 3-point quadratic interpolation) completely offline.
// Requires local TZ (e.g., TZ_PACIFIC) to be configured via setenv/tzset.
bool compute(time_t nowEpoch, double latDeg, double lonDeg, AstroData& out);

} // namespace AstroCalc
