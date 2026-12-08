#pragma once

// Node 1 (Tasmota ESP32-C3: DHT11, INA219, relay) reached over its HTTP command API.
// A background FreeRTOS task polls Status 10 / Status 11 and executes relay commands, so slow
// HTTP calls never block the main loop (MQTT, irrigation, display).

#include "garden_types.h"

namespace node1 {

void begin(const char *host, const char *password);  // host "" disables Node 1
bool enabled();
Node1Data snapshot();                                 // thread-safe copy

// Queue a relay command coming from a gateway RPC. false if the queue is full / disabled.
bool requestRelay(int rpcId, bool on);

struct RelayResult {
    int rpcId;
    bool success;
    bool relayOn;
};
bool popResult(RelayResult &r);  // results of finished relay commands

}  // namespace node1
