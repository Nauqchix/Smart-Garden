#pragma once

#include "protocol.h"

// TODO (T04 / T05): Run `python tinyml/train_export.py` after collecting your dataset
// with `python tinyml/collect_data.py` to overwrite this baseline classifier with
// the trained Decision Tree C++ model exported from scikit-learn.
inline AiState predict_garden_state(float temp_c, float air_hum,
                                    float soil_pct, float light_pct,
                                    float rain_pct) {
    if (rain_pct >= 65.0f || (rain_pct >= 40.0f && soil_pct >= 80.0f)) {
        return AI_FLOOD_RISK;
    }
    if (temp_c >= 36.0f && air_hum <= 45.0f && light_pct >= 70.0f) {
        return AI_HEAT_STRESS;
    }
    if (soil_pct < 35.0f && rain_pct < 30.0f) {
        return AI_NEED_WATER;
    }
    return AI_NORMAL;
}
