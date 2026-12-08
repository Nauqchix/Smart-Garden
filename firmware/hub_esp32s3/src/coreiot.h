#pragma once

// CoreIOT (ThingsBoard) MQTT client for sg-hub: telemetry, RPC, shared attributes and
// the gateway API used to forward the ESP-NOW Node 1 (sg-field-node).

#include <ArduinoJson.h>

namespace coreiot {

// RPC to sg-hub. Fill `reply` and return true on success.
using RpcHandler = bool (*)(const char *method, JsonVariantConst params, JsonDocument &reply);
// Shared attributes, from the boot-time request or a later update (flat key/value object).
using AttrHandler = void (*)(JsonObjectConst attrs);
// RPC addressed to a gateway child device. Reply later with gatewayRpcReply().
using GatewayRpcHandler = void (*)(const char *device, int id, const char *method, JsonVariantConst params);
// Called after every (re)connect, once subscriptions are in place.
using ConnectHandler = void (*)();

struct Handlers {
    RpcHandler rpc = nullptr;
    AttrHandler attributes = nullptr;
    GatewayRpcHandler gatewayRpc = nullptr;
    ConnectHandler connected = nullptr;
};

void begin(const char *host, uint16_t port, const char *token, const Handlers &h);
void loop(uint32_t nowMs);  // reconnect (rate-limited) + process incoming messages
bool connected();

bool telemetry(const JsonDocument &doc);
bool attributes(const JsonDocument &doc);

bool gatewayConnect(const char *device, const char *type);
bool gatewayDisconnect(const char *device);
bool gatewayTelemetry(const char *device, const JsonDocument &values);
bool gatewayRpcReply(const char *device, int id, bool success, const char *error = nullptr);

}  // namespace coreiot
