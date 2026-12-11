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
// Soil calibrated 2026-12-10 (31-sample averages, sensor on 3.3 V):
//   dry = probe in dry paper towel -> 3108 (range 3089-3123)
//   wet = probe in water up to the line -> 1276 (range 1242-1301)
constexpr int SOIL_DRY_RAW = 3108;
constexpr int SOIL_WET_RAW = 1276;
constexpr int RAIN_DRY_RAW = 4095;
constexpr int RAIN_WET_RAW = 1200;

// ESP-NOW only works when C3 and hub share a Wi-Fi channel, and the hub follows its
// access point's channel (hotspots change it on restart). The C3 therefore finds the
// hub's channel itself: it starts on the last channel that worked (saved in flash),
// and after SCAN_AFTER_FAILS unacknowledged packets it tries channels 1..13 until the
// hub ACKs. WIFI_CHANNEL is only the first guess on a freshly flashed board.
constexpr uint8_t WIFI_CHANNEL = 11;
constexpr uint8_t MAX_WIFI_CHANNEL = 13;
constexpr uint8_t SCAN_AFTER_FAILS = 3;    // ~6 s of missed ACKs before scanning
constexpr uint32_t ACK_TIMEOUT_MS = 100;   // wait for the ESP-NOW send result

// ESP32-S3 STA MAC Address captured from S3 boot log (98:A3:16:EB:C8:68).
constexpr uint8_t HUB_MAC[6] = {0x98, 0xA3, 0x16, 0xEB, 0xC8, 0x68};

constexpr unsigned long SEND_INTERVAL_MS = 2000;
constexpr uint8_t RAIN_FAILSAFE_PCT = 70;
// Relay ON but the hub has not ACKed or sent anything for this long (hub off / rebooting):
// switch the pump off locally. The hub turns it back on when it returns, if still needed.
constexpr uint32_t HUB_LOST_RELAY_OFF_MS = 60000;
