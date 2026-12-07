#pragma once

#include <TFT_eSPI.h>
#include <time.h>
#include "dashboard_data.h"

struct RenderStatus {
    time_t nowEpoch;
    time_t nextRefreshEpoch;
    bool wifiConnected;
    int wifiBars;   // 0..4 signal strength bars
    bool weatherFresh;
    bool tideFresh;
    bool gasFresh;
    int batteryPct; // -1 if USB powered or unavailable
};

namespace DisplayUI {

// Draws the complete 800x480 Spectra 6 Warrenton dashboard into `epd`'s framebuffer
// without triggering `epd.update()`.
void draw(EPaper& epd, const DashboardState& state, const RenderStatus& status);

// Renders the complete 800x480 Spectra 6 Warrenton dashboard onto `epd` and triggers `epd.update()`.
void render(EPaper& epd, const DashboardState& state, const RenderStatus& status);

// Renders a compact setup/error screen (e.g., missing secrets.h or WiFi provisioning instructions).
void renderErrorScreen(EPaper& epd, const char* title, const char* detail);

} // namespace DisplayUI
