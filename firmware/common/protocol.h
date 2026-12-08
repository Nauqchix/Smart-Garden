#pragma once

#include <stddef.h>
#include <stdint.h>

constexpr uint16_t SG_PROTO_MAGIC = 0x5347;  // "SG" (Smart Garden)
constexpr uint8_t SG_PROTO_VERSION = 1;

struct __attribute__((packed)) FieldTelemetryPacket {
    uint16_t magic;
    uint8_t version;
    uint32_t seq;
    uint16_t soil_raw;
    uint8_t soil_pct;
    uint16_t rain_raw;
    uint8_t rain_pct;
    uint8_t relay_on;
    uint8_t checksum;
};

struct __attribute__((packed)) FieldCommandPacket {
    uint16_t magic;
    uint8_t version;
    uint32_t seq;
    uint8_t relay_cmd;
    uint8_t auto_mode;
    uint8_t checksum;
};

inline uint8_t sgCalcChecksum(const uint8_t *data, size_t len) {
    uint8_t sum = 0;
    for (size_t i = 0; i < len; ++i) {
        sum ^= data[i];
    }
    return sum;
}
