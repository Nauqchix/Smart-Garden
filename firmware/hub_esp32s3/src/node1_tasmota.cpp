#include "node1_tasmota.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "config.h"

namespace node1 {
namespace {
struct Cmd {
    int rpcId;
    bool on;
};

String baseUrl;
String authQuery;
SemaphoreHandle_t mutex = nullptr;
QueueHandle_t cmdQueue = nullptr;
QueueHandle_t resultQueue = nullptr;
Node1Data data;
uint32_t lastOkMs = 0;

// GET http://<host>/cm?cmnd=<cmnd>  -> parsed JSON
bool tasmotaCmd(const char *cmnd, JsonDocument &out) {
    if (WiFi.status() != WL_CONNECTED) return false;
    String url = baseUrl + "/cm?cmnd=" + cmnd + authQuery;
    WiFiClient client;
    HTTPClient http;
    http.setConnectTimeout(1500);
    http.setTimeout(2000);
    if (!http.begin(client, url)) return false;
    const int code = http.GET();
    bool ok = false;
    if (code == HTTP_CODE_OK) {
        ok = !deserializeJson(out, http.getStream());
    } else {
        Serial.printf("[NODE1] %s -> HTTP %d\n", cmnd, code);
    }
    http.end();
    return ok;
}

// Tasmota reports a single relay as "POWER", several as "POWER1".."POWERn"
bool readPower(JsonVariantConst obj, bool &on) {
    const char *p = obj["POWER1"] | (const char *)nullptr;
    if (!p) p = obj["POWER"] | (const char *)nullptr;
    if (!p) return false;
    on = strcmp(p, "ON") == 0;
    return true;
}

bool poll() {
    JsonDocument sns, sts;
    if (!tasmotaCmd("Status%2010", sns)) return false;  // sensors
    const bool haveSts = tasmotaCmd("Status%2011", sts);  // relay + Wi-Fi

    JsonVariantConst s = sns["StatusSNS"];
    xSemaphoreTake(mutex, portMAX_DELAY);
    JsonVariantConst dht = s["DHT11"];
    data.hasDht = dht.is<JsonObjectConst>() && dht["Temperature"].is<float>();
    if (data.hasDht) {
        data.tempC = dht["Temperature"].as<float>();
        data.humidity = dht["Humidity"].as<float>();
    }
    JsonVariantConst ina = s["INA219"];
    data.hasIna = ina.is<JsonObjectConst>() && ina["Voltage"].is<float>();
    if (data.hasIna) {
        data.voltage = ina["Voltage"].as<float>();
        data.current = ina["Current"].as<float>();
        data.power = ina["Power"].as<float>();
    }
    if (haveSts) {
        JsonVariantConst st = sts["StatusSTS"];
        bool on;
        if (readPower(st, on)) data.relayOn = on;
        data.rssi = st["Wifi"]["Signal"] | data.rssi;
    }
    data.online = true;
    ++data.seq;
    xSemaphoreGive(mutex);
    lastOkMs = millis();
    return true;
}

void runCommand(const Cmd &c) {
    JsonDocument resp;
    const bool ok = tasmotaCmd(c.on ? "Power1%20On" : "Power1%20Off", resp);
    bool on = c.on;
    const bool parsed = ok && readPower(resp.as<JsonVariantConst>(), on);
    if (parsed) {
        xSemaphoreTake(mutex, portMAX_DELAY);
        data.relayOn = on;
        ++data.seq;
        xSemaphoreGive(mutex);
    }
    RelayResult r{c.rpcId, parsed && on == c.on, on};
    xQueueSend(resultQueue, &r, 0);
    Serial.printf("[NODE1] relay -> %s (%s)\n", c.on ? "ON" : "OFF", r.success ? "ok" : "FAILED");
}

void task(void *) {
    uint32_t lastPollMs = 0;
    for (;;) {
        Cmd c;
        const uint32_t since = millis() - lastPollMs;
        const TickType_t wait = since >= NODE1_POLL_MS ? 0 : pdMS_TO_TICKS(NODE1_POLL_MS - since);
        if (xQueueReceive(cmdQueue, &c, wait) == pdTRUE) {
            runCommand(c);
            continue;  // next iteration polls soon after
        }
        lastPollMs = millis();
        poll();
        if (data.online && millis() - lastOkMs > NODE1_OFFLINE_MS) {
            xSemaphoreTake(mutex, portMAX_DELAY);
            data.online = false;
            xSemaphoreGive(mutex);
            Serial.println("[NODE1] offline");
        }
    }
}
}  // namespace

void begin(const char *host, const char *password) {
    mutex = xSemaphoreCreateMutex();
    data.enabled = host && *host;
    if (!data.enabled) {
        Serial.println("[NODE1] disabled (TASMOTA_HOST empty)");
        return;
    }
    baseUrl = String("http://") + host;
    if (password && *password) authQuery = String("&user=admin&password=") + password;
    cmdQueue = xQueueCreate(4, sizeof(Cmd));
    resultQueue = xQueueCreate(4, sizeof(RelayResult));
    xTaskCreatePinnedToCore(task, "node1", 6144, nullptr, 1, nullptr, 0);
    Serial.printf("[NODE1] polling Tasmota at %s\n", host);
}

bool enabled() { return data.enabled; }

Node1Data snapshot() {
    Node1Data copy;
    if (!mutex) return copy;
    xSemaphoreTake(mutex, portMAX_DELAY);
    copy = data;
    xSemaphoreGive(mutex);
    return copy;
}

bool requestRelay(int rpcId, bool on) {
    if (!cmdQueue) return false;
    Cmd c{rpcId, on};
    return xQueueSend(cmdQueue, &c, 0) == pdTRUE;
}

bool popResult(RelayResult &r) { return resultQueue && xQueueReceive(resultQueue, &r, 0) == pdTRUE; }

}  // namespace node1
