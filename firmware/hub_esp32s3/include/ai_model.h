#pragma once

// AI irrigation decision used in Mode::AI.
// Baseline rules (T04 placeholder): replace the body with the decision tree exported by
// tinyml/train_export.py once a dataset with these four features has been collected.
//
// Features: air temperature (C), air humidity (%), soil moisture (%), light (lux).
inline bool ai_should_water(float tempC, float humidity, int soilPct, float lux, int minSoil) {
    const bool haveClimate = !(tempC != tempC) && !(humidity != humidity);  // not NaN
    // clearly dry: always water
    if (soilPct <= minSoil - 5) return true;
    // strong midday sun: wait, most of the water would evaporate
    if (!(lux != lux) && lux > 30000.0f) return false;
    // slightly above the threshold but hot / dry air -> water early
    if (haveClimate && soilPct <= minSoil + 5 && (tempC >= 32.0f || humidity <= 50.0f)) return true;
    return false;
}
