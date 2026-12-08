#include "coreiot.h"

#include <PubSubClient.h>
#include <WiFi.h>

#include "config.h"

namespace coreiot {
namespace {
WiFiClient net;
PubSubClient mqtt(net);
Handlers handlers;
const char *token = nullptr;
const char *brokerHost = "";
char txBuf[MQTT_BUFFER];  // only used from loop() context
uint32_t lastAttemptMs = 0;
bool everAttempted = false;

constexpr const char *TOPIC_TELEMETRY = "v1/devices/me/telemetry";
constexpr const char *TOPIC_ATTR = "v1/devices/me/attributes";
constexpr const char *TOPIC_ATTR_REQ = "v1/devices/me/attributes/request/1";
constexpr const char *TOPIC_ATTR_RESP = "v1/devices/me/attributes/response/";
constexpr const char *TOPIC_RPC_REQ = "v1/devices/me/rpc/request/";
constexpr const char *TOPIC_RPC_RESP = "v1/devices/me/rpc/response/";
constexpr const char *TOPIC_GW_CONNECT = "v1/gateway/connect";
constexpr const char *TOPIC_GW_DISCONNECT = "v1/gateway/disconnect";
constexpr const char *TOPIC_GW_TELEMETRY = "v1/gateway/telemetry";
constexpr const char *TOPIC_GW_RPC = "v1/gateway/rpc";

bool publishDoc(const char *topic, const JsonDocument &doc) {
    if (!mqtt.connected()) return false;
    const size_t n = serializeJson(doc, txBuf, sizeof(txBuf));
    if (n == 0 || n >= sizeof(txBuf) - 1) {
        Serial.printf("[MQTT] payload too large for %s\n", topic);
        return false;
    }
    return mqtt.publish(topic, (const uint8_t *)txBuf, n, false);
}

bool startsWith(const char *s, const char *prefix) { return strncmp(s, prefix, strlen(prefix)) == 0; }

void onMessage(char *topic, uint8_t *payload, unsigned int len) {
    JsonDocument in;
    // const input -> ArduinoJson copies strings, so publishing from a handler
    // (which reuses PubSubClient's buffer) cannot corrupt the parsed message
    const DeserializationError err = deserializeJson(in, (const uint8_t *)payload, len);
    if (err) {
        Serial.printf("[MQTT] bad JSON on %s: %s\n", topic, err.c_str());
        return;
    }

    if (startsWith(topic, TOPIC_RPC_REQ)) {
        char requestId[16];
        strlcpy(requestId, topic + strlen(TOPIC_RPC_REQ), sizeof(requestId));
        const char *method = in["method"] | "";
        Serial.printf("[RPC] #%s %s\n", requestId, method);
        JsonDocument reply;
        bool ok = handlers.rpc && handlers.rpc(method, in["params"], reply);
        if (!ok && !reply["error"].is<const char *>()) reply["error"] = "unsupported method";
        reply["success"] = ok;
        char respTopic[64];
        snprintf(respTopic, sizeof(respTopic), "%s%s", TOPIC_RPC_RESP, requestId);
        publishDoc(respTopic, reply);
    } else if (startsWith(topic, TOPIC_ATTR_RESP)) {
        // {"shared":{...}} answer to our boot-time request
        if (handlers.attributes && in["shared"].is<JsonObjectConst>()) handlers.attributes(in["shared"]);
    } else if (strcmp(topic, TOPIC_ATTR) == 0) {
        // live update: {"min_soil":35} (or {"deleted":[...]} which we ignore)
        if (handlers.attributes && !in["deleted"].is<JsonArrayConst>()) handlers.attributes(in.as<JsonObjectConst>());
    } else if (strcmp(topic, TOPIC_GW_RPC) == 0) {
        // {"device":"sg-field-node","data":{"id":1,"method":"setRelay","params":true}}
        const char *device = in["device"] | "";
        JsonVariantConst data = in["data"];
        if (handlers.gatewayRpc) handlers.gatewayRpc(device, data["id"] | -1, data["method"] | "", data["params"]);
    }
}

bool tryConnect() {
    char clientId[32];
    snprintf(clientId, sizeof(clientId), "sg-hub-%06llx", ESP.getEfuseMac() & 0xFFFFFFULL);
    Serial.printf("[MQTT] connecting to %s ...\n", brokerHost);
    if (!mqtt.connect(clientId, token, nullptr)) {
        Serial.printf("[MQTT] connect failed, state=%d (5 = bad token)\n", mqtt.state());
        return false;
    }
    mqtt.subscribe("v1/devices/me/rpc/request/+");
    mqtt.subscribe(TOPIC_ATTR);
    mqtt.subscribe("v1/devices/me/attributes/response/+");
    mqtt.subscribe(TOPIC_GW_RPC);
    mqtt.publish(TOPIC_ATTR_REQ,
                 "{\"sharedKeys\":\"min_soil,max_soil,schedule,fw_title,fw_version,fw_size,"
                 "fw_checksum,fw_checksum_algorithm\"}");
    Serial.println("[MQTT] connected");
    if (handlers.connected) handlers.connected();
    return true;
}
}  // namespace

void begin(const char *host, uint16_t port, const char *tok, const Handlers &h) {
    token = tok;
    brokerHost = host;
    handlers = h;
    mqtt.setServer(host, port);
    mqtt.setBufferSize(MQTT_BUFFER);
    mqtt.setKeepAlive(30);
    mqtt.setSocketTimeout(5);
    mqtt.setCallback(onMessage);
}

void loop(uint32_t nowMs) {
    if (mqtt.connected()) {
        mqtt.loop();
        return;
    }
    if (WiFi.status() != WL_CONNECTED) return;
    if (everAttempted && nowMs - lastAttemptMs < MQTT_RETRY_MS) return;
    everAttempted = true;
    lastAttemptMs = nowMs;
    tryConnect();
}

bool connected() { return mqtt.connected(); }

bool telemetry(const JsonDocument &doc) { return publishDoc(TOPIC_TELEMETRY, doc); }
bool attributes(const JsonDocument &doc) { return publishDoc(TOPIC_ATTR, doc); }

bool gatewayConnect(const char *device, const char *type) {
    JsonDocument d;
    d["device"] = device;
    d["type"] = type;
    return publishDoc(TOPIC_GW_CONNECT, d);
}

bool gatewayDisconnect(const char *device) {
    JsonDocument d;
    d["device"] = device;
    return publishDoc(TOPIC_GW_DISCONNECT, d);
}

bool gatewayTelemetry(const char *device, const JsonDocument &values) {
    JsonDocument d;
    d[device].to<JsonArray>().add(values);
    return publishDoc(TOPIC_GW_TELEMETRY, d);
}

bool gatewayRpcReply(const char *device, int id, bool success, const char *error) {
    JsonDocument d;
    d["device"] = device;
    d["id"] = id;
    d["data"]["success"] = success;
    if (error) d["data"]["error"] = error;
    return publishDoc(TOPIC_GW_RPC, d);
}

}  // namespace coreiot
