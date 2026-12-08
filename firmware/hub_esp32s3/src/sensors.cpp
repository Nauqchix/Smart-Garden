#include "sensors.h"

#include <Arduino.h>
#include <BH1750.h>
#include <DHT.h>

#include "config.h"

namespace {
DHT dht(PIN_DHT, DHT22);
BH1750 lightMeter(BH1750_ADDR);
bool bh1750Ready = false;
uint32_t lastDhtMs = 0;
uint32_t lastLuxMs = 0;
uint8_t dhtFailCount = 0;
}  // namespace

void sensorsBegin() {
    dht.begin();
    bh1750Ready = lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);
    Serial.printf("[SENSORS] DHT22 ready | BH1750 %s\n",
                  bh1750Ready ? "OK (0x23)" : "not detected");
}

bool sensorsUpdate(uint32_t nowMs, SensorData &out) {
    bool changed = false;

    if (lastDhtMs == 0 || nowMs - lastDhtMs >= DHT_READ_MS) {
        lastDhtMs = nowMs;
        const float t = dht.readTemperature();
        const float h = dht.readHumidity();
        if (!isnan(t) && !isnan(h)) {
            out.tempC = t;
            out.humidity = h;
            out.dhtOk = true;
            dhtFailCount = 0;
        } else if (++dhtFailCount >= 3) {
            out.dhtOk = false;
        }
        changed = true;
    }

    if (bh1750Ready && (lastLuxMs == 0 || nowMs - lastLuxMs >= LUX_READ_MS)) {
        lastLuxMs = nowMs;
        const float lux = lightMeter.readLightLevel();
        if (lux >= 0.0f) {
            out.lux = lux;
            out.luxOk = true;
        } else {
            out.luxOk = false;
        }
        changed = true;
    }

    return changed;
}
