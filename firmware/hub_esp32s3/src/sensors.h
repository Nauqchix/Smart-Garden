#pragma once

#include "garden_types.h"

// DHT11 (GPIO3), capacitive soil sensor (GPIO14) and BH1750 (I2C).
// Call sensorsBegin() after Wire.begin().
void sensorsBegin();
// Non-blocking scheduler: each sensor is read at its own interval. Returns true when any value changed.
bool sensorsUpdate(uint32_t nowMs, SensorData &out);
