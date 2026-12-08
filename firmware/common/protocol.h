#pragma once

#include <stddef.h>
#include <stdint.h>

constexpr uint16_t PROTOCOL_MAGIC = 0x5347;  // "SG" (Smart Garden)
constexpr uint8_t PROTOCOL_VERSION = 1;

enum AiState : uint8_t {
    AI_NORMAL = 0,
    AI_NEED_WATER = 1,
    AI_FLOOD_RISK = 2,
    AI_HEAT_STRESS = 3,
};

inline const char *aiStateToString(AiState state) {
    switch (state) {
        case AI_NEED_WATER:
            return "NEED_WATER";
        case AI_FLOOD_RISK:
            return "FLOOD_RISK";
        case AI_HEAT_STRESS:
            return "HEAT_STRESS";
        case AI_NORMAL:
        default:
            return "NORMAL";
    }
}

struct __attribute__((packed)) SensorPacket {
    uint16_t magic;
    uint8_t version;
    uint32_t seq;
    uint16_t soil_raw;
    uint8_t soil_pct;
    uint16_t light_raw;
    uint8_t light_pct;
    uint16_t rain_raw;
    uint8_t rain_pct;
    uint8_t relay_on;
    uint8_t checksum;
};

struct __attribute__((packed)) CommandPacket {
    uint16_t magic;
    uint8_t version;
    uint32_t seq;
    uint8_t relay_cmd;
    uint8_t auto_mode;
    uint8_t checksum;
};

inline uint8_t calcChecksum(const uint8_t *data, size_t len) {
    uint8_t sum = 0;
    for (size_t i = 0; i < len; ++i) {
        sum ^= data[i];
    }
    return sum;
}
