#pragma once

#include <stdint.h>

// ============================================================================
// Smart Garden Node 2 Hub - ESP32-S3 DevKitC-1
// Pinout tailored to the user's actual hardware:
//   Hub (ESP32-S3): DHT22 (GPIO6), BH1750 + LCD 16x2 I2C (SDA=8, SCL=9), NeoPixel (GPIO48)
//   Field Node (ESP32-C3 SuperMini via ESP-NOW): Soil, Rain, Relay
// ============================================================================

constexpr uint8_t PIN_DHT = 6;        // DHT22 DATA pin (3.3V)
constexpr uint8_t PIN_I2C_SDA = 8;    // LCD 16x2 I2C SDA
constexpr uint8_t PIN_I2C_SCL = 9;    // LCD 16x2 I2C SCL
constexpr uint8_t PIN_STATUS_LED = 48;  // Onboard RGB NeoPixel (GPIO38 on some clones)

// --- I2C Devices -------------------------------------------------------------
constexpr uint8_t LCD_ADDR_CANDIDATES[] = {0x27, 0x3F, 0x21};
constexpr uint8_t BH1750_ADDR = 0x23;        // ADDR low or floating (0x5C if ADDR high)

// --- Timing (ms) -------------------------------------------------------------
constexpr uint32_t DHT_READ_MS = 2500;       // DHT22 requires >= 2 s between reads
constexpr uint32_t LUX_READ_MS = 1000;       // BH1750 polling interval
constexpr uint32_t TELEMETRY_MS = 5000;      // Periodic CoreIOT telemetry interval
constexpr uint32_t LCD_PAGE_MS = 3000;
constexpr uint32_t NODE1_OFFLINE_MS = 12000; // ESP-NOW Node 1 timeout
constexpr uint32_t MQTT_RETRY_MS = 5000;
constexpr uint32_t WIFI_RETRY_MS = 10000;

// --- Irrigation defaults (overridden by CoreIOT shared attributes) -----------
constexpr int DEFAULT_MIN_SOIL = 40;         // AUTO starts at soil <= min_soil
constexpr int DEFAULT_MAX_SOIL = 80;         // AUTO stops at (min+max)/2
constexpr int DEFAULT_RAIN_STOP = 50;        // Block/stop auto watering when rain >= rain_stop
constexpr int FLOOD_RAIN_PCT = 70;           // Critical flood-risk threshold
constexpr uint32_t MANUAL_OFF_LOCKOUT_S = 60;
constexpr uint32_t MAX_PUMP_RUN_S = 900;     // 15-minute safety cut-off
constexpr uint32_t MAX_RUN_COOLDOWN_S = 600; // after a safety cut-off, automatic modes wait this long
constexpr uint32_t RELAY_RETRY_MS = 250;     // resend a relay command the radio could not send
constexpr uint32_t RELAY_RESYNC_MS = 1500;   // resend when the C3's reported relay differs from the hub
constexpr uint32_t AI_WATER_S = 90;          // AI mode watering burst
constexpr uint32_t SCHEDULE_WINDOW_S = 60;
constexpr float HEAT_STRESS_C = 38.0f;
constexpr const char *TZ_INFO = "ICT-7";     // Vietnam, UTC+7

// --- CoreIOT -----------------------------------------------------------------
constexpr const char *FIELD_DEVICE_NAME = "sg-field-node";
constexpr const char *FIELD_DEVICE_TYPE = "SG Field Node ESP32-C3";
constexpr uint16_t MQTT_BUFFER = 2048;

#ifndef FW_TITLE
#define FW_TITLE "sg-hub"
#endif
#ifndef FW_VERSION
#define FW_VERSION "2.0.0"
#endif
