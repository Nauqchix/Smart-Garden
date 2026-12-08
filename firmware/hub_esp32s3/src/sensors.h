#pragma once

#include "garden_types.h"

// Hub local sensors: DHT22 (GPIO6) + BH1750 illuminance (I2C 0x23, SDA=GPIO8, SCL=GPIO9).
// Call sensorsBegin() after Wire.begin(). Soil & Rain arrive from Node 1 via ESP-NOW.
void sensorsBegin();
bool sensorsUpdate(uint32_t nowMs, SensorData &out);
