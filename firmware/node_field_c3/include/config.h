#pragma once

#include <stdint.h>

// ESP32-C3 SuperMini safe ADC1 & digital pins (avoids GPIO2 strapping & GPIO5 ADC2).
constexpr uint8_t PIN_SOIL = 0;   // ADC1_CH0 (3.3V)
constexpr uint8_t PIN_RAIN = 3;   // ADC1_CH3 (3.3V)
constexpr uint8_t PIN_RELAY = 4;  // Digital output to 5V Relay IN
constexpr uint8_t PIN_LED = 8;    // Onboard LED on ESP32-C3 SuperMini (active-LOW)

// Set true for active-LOW optocoupler relay modules; false for active-HIGH modules.
constexpr bool RELAY_ACTIVE_LOW = true;

// 12-bit ADC calibration endpoints (measure dry/wet raw values in Serial Monitor).
constexpr int SOIL_DRY_RAW = 3800;
constexpr int SOIL_WET_RAW = 1300;
constexpr int RAIN_DRY_RAW = 4095;
constexpr int RAIN_WET_RAW = 1200;

// Must match the Wi-Fi channel printed by ESP32-S3 hub ("[WIFI] Connected! ... | Channel=N").
// Iphone 12 hotspot = channel 6; current Wi-Fi (192.168.36.x) = channel 11.
constexpr uint8_t WIFI_CHANNEL = 11;

// ESP32-S3 STA MAC Address captured from S3 boot log (98:A3:16:EB:C8:68).
constexpr uint8_t HUB_MAC[6] = {0x98, 0xA3, 0x16, 0xEB, 0xC8, 0x68};

constexpr unsigned long SEND_INTERVAL_MS = 2000;
constexpr uint8_t RAIN_FAILSAFE_PCT = 70;
