#include "sensors.h"

#include <Arduino.h>
#include <BH1750.h>
#include <DHT.h>

#include "config.h"

namespace {
DHT dht(PIN_DHT, DHT11);
BH1750 lightMeter(BH1750_ADDR);
bool luxReady = false;
uint32_t lastSoilMs = 0, lastDhtMs = 0, lastLuxMs = 0;
uint8_t dhtFailCount = 0;

int readSoilRaw() {
    long sum = 0;
    constexpr int samples = 8;
    for (int i = 0; i < samples; ++i) sum += analogRead(PIN_SOIL);
    return (int)(sum / samples);
}
}  // namespace

void sensorsBegin() {
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_SOIL, ADC_11db);  // full 0..3.3 V range
    dht.begin();
    luxReady = lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);
    Serial.printf("[SENS] BH1750 %s at 0x%02X\n", luxReady ? "ready" : "NOT found", BH1750_ADDR);
}

bool sensorsUpdate(uint32_t nowMs, SensorData &d) {
    bool changed = false;

    if (lastSoilMs == 0 || nowMs - lastSoilMs >= SOIL_READ_MS) {
        lastSoilMs = nowMs;
        const int raw = readSoilRaw();
        int pct = map(raw, SOIL_RAW_DRY, SOIL_RAW_WET, 0, 100);
        pct = constrain(pct, 0, 100);
        changed |= (raw != d.soilRaw) || (pct != d.soilPct);
        d.soilRaw = raw;
        d.soilPct = pct;
    }

    if (lastDhtMs == 0 || nowMs - lastDhtMs >= DHT_READ_MS) {
        lastDhtMs = nowMs;
        const float h = dht.readHumidity();
        const float t = dht.readTemperature();
        if (isnan(h) || isnan(t)) {
            // tolerate a single glitch, report an error after 3 failed reads in a row (~6 s)
            if (dhtFailCount < 255) ++dhtFailCount;
            if (dhtFailCount >= 3 && d.dhtOk) {
                d.dhtOk = false;
                changed = true;
                Serial.println("[SENS] DHT11 read error - check wiring on GPIO3");
            }
        } else {
            dhtFailCount = 0;
            changed |= !d.dhtOk || t != d.tempC || h != d.humidity;
            d.dhtOk = true;
            d.tempC = t;
            d.humidity = h;
        }
    }

    if (luxReady && (lastLuxMs == 0 || nowMs - lastLuxMs >= LUX_READ_MS)) {
        lastLuxMs = nowMs;
        if (lightMeter.measurementReady()) {
            const float lx = lightMeter.readLightLevel();
            if (lx >= 0) {
                changed |= !d.luxOk || fabsf(lx - d.lux) >= 1.0f;
                d.lux = lx;
                d.luxOk = true;
            } else {
                d.luxOk = false;
            }
        }
    }
    return changed;
}
