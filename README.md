# Warrenton, Oregon Dashboard — Seeed Studio reTerminal E1002

An 800×480 6-color E Ink Spectra 6 dashboard for **Warrenton, Oregon** running on the **Seeed Studio reTerminal E1002** (ESP32-S3).

## Features
- **Current Weather & Daily Forecast** via Google Maps Platform Weather API (`currentConditions:lookup` + `forecast/days:lookup`)
- **Custom 6-Color Spectra 6 Weather Art** (`weather_art`) crafted specifically for the E1002's 6 native pigments (no dithering artifacts)
- **Local Gas Prices** (24-hour cached refresh) via Google Places API (New) `fuelOptions` for pinned Warrenton stations:
  1. Costco Gas Station — 1804 SE Ensign Ln, Warrenton, OR 97146
  2. Fred Meyer Fuel Center — 695 S Oregon Coast Hwy, Warrenton, OR 97146
  3. Shell — 58 E Harbor St, Warrenton, OR 97146
- **Tides & 24-Hour Curve** via NOAA CO-OPS station `9439040` (Astoria, OR) with documented offsets for Warrenton, Skipanon River (`TWC0883`)
- **Overnight Screen-Wear Protection**: Active 60-minute refreshes from **5:00 AM – 8:00 PM PT** (`America/Los_Angeles`), deep-sleeping overnight from **8:00 PM – 5:00 AM PT** with zero screen refreshes
- **Manual Refresh (`KEY0`, GPIO 3)**: Wake immediately anytime for an on-demand update
- **RTC Stale-Data Resilience**: Preserves cached weather, tide, and gas data across deep-sleep cycles

## Google Cloud API Setup
Enable the following APIs in the same Google Cloud project and create an API key:
1. **Weather API** (`weather.googleapis.com`)
2. **Places API (New)** (`places.googleapis.com`)

## Secrets Configuration
Copy `include/secrets.example.h` to `include/secrets.h` and fill in your Wi-Fi and Google API key:
```cpp
#define WIFI_SSID           "your-ssid"
#define WIFI_PASSWORD       "your-password"
#define GOOGLE_MAPS_API_KEY "your-google-api-key"
```
`include/secrets.h` is listed in `.gitignore`.

## Build & Flash (PlatformIO)
```powershell
# Build firmware
C:\Users\danie\.platformio\penv\Scripts\pio.exe run

# Flash to COM6
C:\Users\danie\.platformio\penv\Scripts\pio.exe run -t upload --upload-port COM6

# Open serial monitor
C:\Users\danie\.platformio\penv\Scripts\pio.exe device monitor -p COM6 -b 115200
```
