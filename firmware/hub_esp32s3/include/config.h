#pragma once

#include <stdint.h>

// Generic ESP32-S3 DevKit pin mapping
// Avoids strapping pins (GPIO0/3/45/46), USB (GPIO19/20), and Octal PSRAM (GPIO35-37).
constexpr uint8_t PIN_DHT22 = 6;      // DHT22 DATA pin
constexpr uint8_t PIN_I2C_SDA = 8;    // Standard ESP32-S3 DevKit I2C SDA
constexpr uint8_t PIN_I2C_SCL = 9;    // Standard ESP32-S3 DevKit I2C SCL
constexpr uint8_t PIN_NEOPIXEL = 48;  // Onboard RGB NeoPixel (GPIO38 on some DevKit clones)

// Candidate LCD 16x2 I2C addresses (PCF8574 modules typically use 0x27 or 0x3F).
constexpr uint8_t LCD_ADDR_CANDIDATES[] = {0x27, 0x3F, 0x21};

// Timing intervals
constexpr unsigned long SENSOR_LCD_PERIOD_MS = 2500;
constexpr unsigned long TELEMETRY_PERIOD_MS = 5000;
constexpr unsigned long C3_OFFLINE_TIMEOUT_MS = 10000;

// Default automation thresholds (overridable via CoreIOT Shared Attributes)
constexpr uint8_t DEFAULT_SOIL_DRY_THR = 35;
constexpr uint8_t DEFAULT_SOIL_WET_THR = 65;
constexpr uint8_t DEFAULT_RAIN_WET_THR = 50;
constexpr float DEFAULT_TEMP_HIGH_THR = 38.0f;
