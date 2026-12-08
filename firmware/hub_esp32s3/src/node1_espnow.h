#pragma once

#include <stdint.h>

#include "garden_types.h"

namespace node1 {

// Initializes ESP-NOW reception for the ESP32-C3 Field Node (call after WiFi.mode).
void begin();

// Updates Node 1 online/offline state based on NODE1_OFFLINE_MS timeout.
void tick(uint32_t nowMs);

// Returns a thread-safe copy of the latest ESP32-C3 telemetry.
Node1Data snapshot();

// Sends a bidirectional ESP-NOW command packet to toggle the Field Node relay.
bool sendCommand(bool relayOn, bool autoMode);

// Returns true once a Field Node peer MAC has been learned from an incoming packet.
bool hasPeer();

}  // namespace node1
