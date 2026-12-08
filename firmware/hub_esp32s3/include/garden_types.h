#pragma once

#include <math.h>
#include <stdint.h>

enum class Mode : uint8_t { MANUAL, AUTO, SCHEDULE, AI };
enum class Trigger : uint8_t { NONE, MANUAL, SCHEDULE, PROFILE, AI, DEVICE };

inline const char *modeName(Mode m) {
    switch (m) {
        case Mode::MANUAL: return "MANUAL";
        case Mode::AUTO: return "AUTO";
        case Mode::SCHEDULE: return "SCHEDULE";
        case Mode::AI: return "AI";
    }
    return "AUTO";
}

inline bool parseMode(const char *s, Mode &out) {
    if (!s) return false;
    struct { const char *n; Mode m; } t[] = {
        {"MANUAL", Mode::MANUAL}, {"AUTO", Mode::AUTO}, {"SCHEDULE", Mode::SCHEDULE}, {"AI", Mode::AI}};
    for (auto &e : t) {
        const char *a = s, *b = e.n;
        while (*a && *b && ((*a | 0x20) == (*b | 0x20))) { ++a; ++b; }
        if (!*a && !*b) { out = e.m; return true; }
    }
    return false;
}

inline const char *triggerName(Trigger t) {
    switch (t) {
        case Trigger::NONE: return "NONE";
        case Trigger::MANUAL: return "MANUAL";
        case Trigger::SCHEDULE: return "SCHEDULE";
        case Trigger::PROFILE: return "PROFILE";
        case Trigger::AI: return "AI";
        case Trigger::DEVICE: return "DEVICE";
    }
    return "NONE";
}

struct SensorData {
    int soilRaw = 0;
    int soilPct = 0;
    float tempC = NAN;
    float humidity = NAN;
    bool dhtOk = false;
    float lux = NAN;
    bool luxOk = false;
};

struct Node1Data {
    bool enabled = false;   // TASMOTA_HOST configured
    bool online = false;
    bool hasDht = false;
    bool hasIna = false;
    float tempC = NAN;
    float humidity = NAN;
    float voltage = NAN;
    float current = NAN;
    float power = NAN;
    bool relayOn = false;
    int rssi = 0;
    uint32_t seq = 0;       // increments on every successful poll
};
