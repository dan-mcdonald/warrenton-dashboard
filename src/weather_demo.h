#pragma once

#include <TFT_eSPI.h>

namespace WeatherDemo {

// Initializes buttons, serial help, and renders the first weather QA screen.
void setup(EPaper& epd);

// Polls the top Prev/Next/Green buttons (and Serial commands) to cycle weather graphics.
void loop(EPaper& epd);

} // namespace WeatherDemo
