#pragma once

#include <stdint.h>

// ============================================================================
// Smart Garden Node 2 hub - ESP32-S3 DevKitC-1 (same board as Watering_System_gateway)
// Pin map kept from Watering_System_gateway for soil / DHT11 / relay / LCD / LED.
// New modules use free GPIOs that avoid strapping (0, 45, 46), USB (19, 20 when
// native USB is used), flash (26-32) and octal PSRAM (35-37).
// ============================================================================

// --- from Watering_System_gateway -------------------------------------------
constexpr uint8_t PIN_DHT = 3;          // DHT11 DATA
constexpr uint8_t PIN_SOIL = 14;        // capacitive soil sensor AO (12-bit ADC)
constexpr uint8_t PIN_RELAY = 4;        // pump relay IN
constexpr bool RELAY_ACTIVE_LOW = true; // drive LOW to energize the relay
constexpr uint8_t PIN_I2C_SDA = 8;      // LCD 16x2 (PCF8574) + BH1750
constexpr uint8_t PIN_I2C_SCL = 9;
constexpr uint8_t PIN_ALERT_LED = 20;   // alert LED. GPIO20 = native USB D+:
                                        // flash/monitor through the UART USB port.

// --- new modules --------------------------------------------------------------
constexpr uint8_t PIN_SEG_DATA = 5;     // 74HC595 SDI / DIO
constexpr uint8_t PIN_SEG_CLK = 6;      // 74HC595 SCLK / SHCP
constexpr uint8_t PIN_SEG_LATCH = 7;    // 74HC595 RCLK / LOAD / STCP
constexpr bool SEG_COMMON_ANODE = true; // most 2-digit 74HC595 modules are common anode
constexpr bool SEG_SWAP_DIGITS = false; // set true if the two digits show reversed

constexpr uint8_t PIN_TL_RED = 15;      // traffic light module R
constexpr uint8_t PIN_TL_YELLOW = 16;   // traffic light module Y
constexpr uint8_t PIN_TL_GREEN = 17;    // traffic light module G

constexpr uint8_t PIN_BUTTON = 18;      // optional 12x12 push button to GND (manual pump toggle)

// --- I2C devices --------------------------------------------------------------
constexpr uint8_t LCD_ADDR_CANDIDATES[] = {0x27, 0x3F, 0x21};
constexpr uint8_t BH1750_ADDR = 0x23;   // ADDR pin low (GY-302 default); 0x5C if ADDR high

// --- soil calibration (same values as Watering_System_gateway) ----------------
constexpr int SOIL_RAW_DRY = 4095;
constexpr int SOIL_RAW_WET = 1200;

// --- timing (ms) ----------------------------------------------------------------
constexpr uint32_t SOIL_READ_MS = 500;
constexpr uint32_t DHT_READ_MS = 2000;      // DHT11 needs >= 1 s between reads
constexpr uint32_t LUX_READ_MS = 1000;
constexpr uint32_t TELEMETRY_MS = 5000;     // periodic telemetry to CoreIOT
constexpr uint32_t LCD_PAGE_MS = 3000;
constexpr uint32_t NODE1_POLL_MS = 5000;    // Tasmota HTTP poll period
constexpr uint32_t NODE1_OFFLINE_MS = 20000;
constexpr uint32_t MQTT_RETRY_MS = 5000;
constexpr uint32_t WIFI_RETRY_MS = 10000;

// --- irrigation defaults (overridden by CoreIOT shared attributes) ------------
constexpr int DEFAULT_MIN_SOIL = 40;        // AUTO starts at soil <= min_soil
constexpr int DEFAULT_MAX_SOIL = 80;        // AUTO stops at (min+max)/2
constexpr uint32_t MANUAL_OFF_LOCKOUT_S = 60;   // after manual OFF, AUTO/AI wait this long
constexpr uint32_t MAX_PUMP_RUN_S = 900;        // safety cut-off for any trigger
constexpr uint32_t AI_WATER_S = 90;             // AI mode watering burst
constexpr uint32_t SCHEDULE_WINDOW_S = 60;      // slot may start up to 60 s late
constexpr float HEAT_STRESS_C = 38.0f;
constexpr const char *TZ_INFO = "ICT-7";        // Vietnam, UTC+7

// --- CoreIOT ------------------------------------------------------------------
constexpr const char *FIELD_DEVICE_NAME = "sg-field-node";
constexpr const char *FIELD_DEVICE_TYPE = "SG Field Node Tasmota";
constexpr uint16_t MQTT_BUFFER = 2048;

#ifndef FW_TITLE
#define FW_TITLE "sg-hub"
#endif
#ifndef FW_VERSION
#define FW_VERSION "2.0.0"
#endif
