#pragma once

#include <stdint.h>

// ESP32-C3 SuperMini safe ADC1 & digital pins (avoiding GPIO2 strapping & ADC2).
constexpr uint8_t PIN_SOIL = 0;   // ADC1_CH0
constexpr uint8_t PIN_LIGHT = 1;  // ADC1_CH1
constexpr uint8_t PIN_RAIN = 3;   // ADC1_CH3
constexpr uint8_t PIN_RELAY = 4;  // Digital output to Relay IN
constexpr uint8_t PIN_LED = 8;    // Onboard LED on ESP32-C3 SuperMini (active-LOW)

// Set true for active-LOW optocoupler relay modules; false for active-HIGH modules.
constexpr bool RELAY_ACTIVE_LOW = true;

// ADC calibration endpoints (measure dry/wet and dark/bright raw values in Serial Monitor).
constexpr int SOIL_DRY_RAW = 3800;
constexpr int SOIL_WET_RAW = 1300;
constexpr int LIGHT_DARK_RAW = 3900;
constexpr int LIGHT_BRIGHT_RAW = 300;
constexpr int RAIN_DRY_RAW = 4095;
constexpr int RAIN_WET_RAW = 1200;

// Must match the Wi-Fi channel used by ESP32-S3 (router channel).
constexpr uint8_t WIFI_CHANNEL = 1;

// Replace with ESP32-S3 STA MAC Address printed on S3 boot.
constexpr uint8_t HUB_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

constexpr unsigned long SEND_INTERVAL_MS = 2000;
constexpr uint8_t RAIN_FAILSAFE_PCT = 70;
