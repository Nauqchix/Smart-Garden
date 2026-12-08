#pragma once

#include <math.h>

// AI irrigation decision used in Mode::AI.
// Baseline rules (T04 placeholder): replace this file with the trained model exported by
// tinyml/train_export.py once a dataset with these 5 features has been collected.
//
// Features: temperature (C), humidity (%), soilPct (%), lux (lx), rainPct (%).
inline bool ai_should_water(float tempC, float humidity, int soilPct, float lux, int rainPct,
                            int minSoil) {
    const bool haveClimate = isfinite(tempC) && isfinite(humidity);
    // Rain or wet surface: skip watering
    if (rainPct >= 50) return false;
    // Clearly dry soil: water
    if (soilPct <= minSoil - 5) return true;
    // Strong midday sun (> 30000 lx): wait to reduce evaporation
    if (isfinite(lux) && lux > 30000.0f) return false;
    // Near threshold + warm/dry air -> water early
    if (haveClimate && soilPct <= minSoil + 5 && (tempC >= 32.0f || humidity <= 50.0f)) return true;
    return false;
}
