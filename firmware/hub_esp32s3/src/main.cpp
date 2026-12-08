// Smart Garden - Node 2 hub (ESP32-S3 DevKitC-1)
// Contract: coreiot/DEVICE_CONTRACT.md  (device sg-hub, gateway for sg-field-node)
//
//  sensors  : soil (GPIO14), DHT11 (GPIO3), BH1750 (I2C)
//  actuators: pump relay (GPIO4), LCD 16x2, 2-digit 7-seg, traffic light, alert LED, button
//  cloud    : CoreIOT MQTT telemetry / RPC / shared attributes / gateway / OTA
//  local    : web server on port 80

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include <Wire.h>
#include <time.h>

#include "config.h"
#include "coreiot.h"
#include "display.h"
#include "garden_types.h"
#include "irrigation.h"
#include "node1_tasmota.h"
#include "ota.h"
#include "sensors.h"
#include "web_local.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h not found - copy secrets.example.h to secrets.h and fill it in"
#include "secrets.example.h"
#endif

namespace {

SensorData sens;
Irrigation irr;
Node1Data n1;
Preferences prefs;

bool lastPublishedPump = false;
Mode lastPublishedMode = Mode::AUTO;
bool stateDirty = true;          // pump / mode changed -> publish now
bool gwChildConnected = false;   // v1/gateway/connect sent in this MQTT session
uint32_t lastN1Seq = 0;
bool lastN1Online = false;
uint32_t lastTelemetryMs = 0;
uint32_t lastWifiTryMs = 0;
uint32_t lastLcdPageMs = 0;
uint8_t lcdPage = 0;

// ---------------------------------------------------------------- helpers
LocalTime localNow() {
    LocalTime t;
    struct tm tmv;
    if (time(nullptr) > 1700000000 && getLocalTime(&tmv, 0)) {
        t.valid = true;
        t.yday = tmv.tm_yday;
        t.minuteOfDay = tmv.tm_hour * 60 + tmv.tm_min;
        t.second = tmv.tm_sec;
    }
    return t;
}

const char *gardenState() {
    if (irr.pumpOn()) return "WATERING";
    if (sens.dhtOk && sens.tempC >= HEAT_STRESS_C) return "HEAT_STRESS";
    if (sens.soilPct < irr.minSoil()) return "NEED_WATER";
    if (n1.enabled && !n1.online) return "NODE_OFFLINE";
    return "NORMAL";
}

void applyRelay() {
    const bool on = irr.pumpOn();
    digitalWrite(PIN_RELAY, (on ^ RELAY_ACTIVE_LOW) ? HIGH : LOW);
}

bool readBool(JsonVariantConst v, bool &out) {
    if (v.is<bool>()) { out = v.as<bool>(); return true; }
    if (v.is<int>()) { out = v.as<int>() != 0; return true; }
    if (v.is<const char *>()) {
        const char *s = v.as<const char *>();
        out = !strcasecmp(s, "true") || !strcasecmp(s, "on") || !strcmp(s, "1");
        return true;
    }
    return false;
}

void saveMode() {
    prefs.putUChar("mode", (uint8_t)irr.mode());
}

// ---------------------------------------------------------------- commands (RPC / web / button)
bool cmdPump(bool on) {
    irr.manual(on, millis(), sens.soilPct);
    applyRelay();
    stateDirty = true;
    return irr.pumpOn() == on;
}

bool cmdMode(const char *name) {
    Mode m;
    if (!parseMode(name, m)) return false;
    irr.setMode(m, millis());
    applyRelay();
    saveMode();
    stateDirty = true;
    Serial.printf("[MODE] %s\n", modeName(m));
    return true;
}

// ---------------------------------------------------------------- telemetry
void fillHubTelemetry(JsonDocument &d, bool full) {
    char next[40];
    irr.nextIrrigationText(next, sizeof(next), localNow());
    d["relay_on"] = irr.pumpOn();
    d["mode"] = modeName(irr.mode());
    d["pump_trigger"] = triggerName(irr.trigger());
    d["next_irrigation"] = next;
    d["garden_state"] = gardenState();
    if (!full) return;
    d["soil_pct"] = sens.soilPct;
    d["soil_raw"] = sens.soilRaw;
    d["dht_ok"] = sens.dhtOk;
    if (sens.dhtOk) {
        d["temperature"] = roundf(sens.tempC * 10) / 10;
        d["humidity"] = (int)roundf(sens.humidity);
    }
    if (sens.luxOk) d["lux"] = (int)roundf(sens.lux);
    if (n1.enabled) d["node1_online"] = n1.online;
    d["fw_version"] = FW_VERSION;
    d["rssi"] = WiFi.RSSI();
    d["uptime_s"] = millis() / 1000;
    d["free_heap"] = ESP.getFreeHeap();
}

void publishNode1() {
    if (!n1.online) return;
    JsonDocument v;
    if (n1.hasDht) {
        v["temperature"] = roundf(n1.tempC * 10) / 10;
        v["humidity"] = (int)roundf(n1.humidity);
    }
    if (n1.hasIna) {
        v["voltage"] = roundf(n1.voltage * 100) / 100;
        v["current"] = roundf(n1.current * 1000) / 1000;
        v["power"] = roundf(n1.power * 100) / 100;
    }
    v["relay_on"] = n1.relayOn;
    v["rssi"] = n1.rssi;
    coreiot::gatewayTelemetry(FIELD_DEVICE_NAME, v);
}

void publishEvents() {
    IrrigationEvent ev;
    while (irr.popEvent(ev)) {
        Serial.printf("[IRR] %s %s soil=%d%% dur=%lus\n", ev.start ? "START" : "STOP", triggerName(ev.trigger),
                      ev.soilPct, (unsigned long)ev.durationS);
        JsonDocument d;
        d["irr_event"] = ev.start ? "START" : "STOP";
        d["irr_trigger"] = triggerName(ev.trigger);
        d["irr_soil"] = ev.soilPct;
        if (!ev.start) d["irr_duration_s"] = ev.durationS;
        coreiot::telemetry(d);  // dropped while offline; the dashboard still gets relay_on
        stateDirty = true;
    }
}

// ---------------------------------------------------------------- CoreIOT handlers
bool onRpc(const char *method, JsonVariantConst params, JsonDocument &reply) {
    if (!strcmp(method, "setPump")) {
        bool on;
        if (!readBool(params, on)) { reply["error"] = "params must be true/false"; return false; }
        const bool ok = cmdPump(on);
        reply["relay_on"] = irr.pumpOn();
        if (!ok) reply["error"] = "a higher priority run is active";
        return ok;
    }
    if (!strcmp(method, "setMode")) {
        const char *m = params.is<const char *>() ? params.as<const char *>() : "";
        if (!cmdMode(m)) { reply["error"] = "mode must be MANUAL/AUTO/SCHEDULE/AI"; return false; }
        reply["mode"] = modeName(irr.mode());
        return true;
    }
    if (!strcmp(method, "getState")) {
        fillHubTelemetry(reply, true);
        return true;
    }
    return false;
}

void onAttributes(JsonObjectConst a) {
    bool changed = false;
    int mn = irr.minSoil(), mx = irr.maxSoil();
    if (a["min_soil"].is<int>()) { mn = a["min_soil"].as<int>(); changed = true; }
    if (a["max_soil"].is<int>()) { mx = a["max_soil"].as<int>(); changed = true; }
    if (changed) {
        irr.setThresholds(mn, mx);
        Serial.printf("[ATTR] min_soil=%d max_soil=%d (AUTO stops at %d)\n", irr.minSoil(), irr.maxSoil(),
                      irr.stopTarget());
        stateDirty = true;
    }
    if (a["schedule"].is<const char *>()) {
        const size_t n = irr.setSchedule(a["schedule"].as<const char *>());
        Serial.printf("[ATTR] schedule \"%s\" -> %u slot(s)\n", a["schedule"].as<const char *>(), (unsigned)n);
        stateDirty = true;
    }
    ota::onSharedAttributes(a);
}

void onGatewayRpc(const char *device, int id, const char *method, JsonVariantConst params) {
    Serial.printf("[GW-RPC] %s #%d %s\n", device, id, method);
    if (strcmp(device, FIELD_DEVICE_NAME) != 0) {
        coreiot::gatewayRpcReply(device, id, false, "unknown device");
        return;
    }
    bool on;
    if (strcmp(method, "setRelay") != 0 || !readBool(params, on)) {
        coreiot::gatewayRpcReply(device, id, false, "use setRelay true/false");
        return;
    }
    if (!node1::requestRelay(id, on)) coreiot::gatewayRpcReply(device, id, false, "node 1 busy or disabled");
    // success reply is sent when the Tasmota call finishes (see handleNode1())
}

void onMqttConnected() {
    gwChildConnected = false;
    stateDirty = true;
    lastTelemetryMs = 0;  // full telemetry right away
    JsonDocument attrs;   // client attributes, handy for finding the local web page
    attrs["local_ip"] = WiFi.localIP().toString();
    attrs["board"] = "ESP32-S3 DevKitC-1";
    attrs["node1_host"] = TASMOTA_HOST;
    coreiot::attributes(attrs);
    ota::onConnected();
}

// ---------------------------------------------------------------- loop pieces
void handleWifi(uint32_t now) {
    if (WiFi.status() == WL_CONNECTED) return;
    if (lastWifiTryMs && now - lastWifiTryMs < WIFI_RETRY_MS) return;
    lastWifiTryMs = now;
    Serial.printf("[WIFI] connecting to %s\n", WIFI_SSID);
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

void handleButton(uint32_t now) {
    static bool lastLevel = HIGH;
    static uint32_t changedMs = 0;
    static bool handled = true;
    const bool level = digitalRead(PIN_BUTTON);
    if (level != lastLevel) { lastLevel = level; changedMs = now; handled = false; }
    if (!handled && level == LOW && now - changedMs > 50) {  // debounced press
        handled = true;
        Serial.println("[BTN] manual pump toggle");
        cmdPump(!irr.pumpOn());
    }
    if (level == HIGH) handled = true;
}

void handleNode1() {
    if (!n1.enabled) return;
    n1 = node1::snapshot();
    node1::RelayResult r;
    while (node1::popResult(r)) {
        coreiot::gatewayRpcReply(FIELD_DEVICE_NAME, r.rpcId, r.success, r.success ? nullptr : "tasmota error");
        n1 = node1::snapshot();
        lastN1Seq = 0;  // force telemetry with the new relay state
    }
    if (!coreiot::connected()) return;
    if (n1.online && !gwChildConnected) {
        gwChildConnected = coreiot::gatewayConnect(FIELD_DEVICE_NAME, FIELD_DEVICE_TYPE);
        lastN1Seq = 0;
    }
    if (!n1.online && gwChildConnected) {
        coreiot::gatewayDisconnect(FIELD_DEVICE_NAME);
        gwChildConnected = false;
    }
    if (n1.online != lastN1Online) {
        lastN1Online = n1.online;
        stateDirty = true;  // node1_online / garden_state changed
        lastTelemetryMs = 0;
    }
    if (n1.online && n1.seq != lastN1Seq) {
        lastN1Seq = n1.seq;
        publishNode1();
    }
}

void handleTelemetry(uint32_t now) {
    if (!coreiot::connected()) return;
    if (irr.pumpOn() != lastPublishedPump || irr.mode() != lastPublishedMode) stateDirty = true;
    if (lastTelemetryMs == 0 || now - lastTelemetryMs >= TELEMETRY_MS) {
        JsonDocument d;
        fillHubTelemetry(d, true);
        if (coreiot::telemetry(d)) {
            lastTelemetryMs = now;
            stateDirty = false;
            lastPublishedPump = irr.pumpOn();
            lastPublishedMode = irr.mode();
        }
    } else if (stateDirty) {
        JsonDocument d;
        fillHubTelemetry(d, false);  // small state update right after a change
        if (coreiot::telemetry(d)) {
            stateDirty = false;
            lastPublishedPump = irr.pumpOn();
            lastPublishedMode = irr.mode();
        }
    }
}

void handleDisplay(uint32_t now) {
    segShowNumber(sens.soilPct);

    const char *gs = gardenState();
    Light l = Light::GREEN;
    if (!strcmp(gs, "WATERING")) l = Light::GREEN_BLINK;
    else if (!strcmp(gs, "HEAT_STRESS")) l = Light::RED;
    else if (!strcmp(gs, "NEED_WATER")) l = Light::YELLOW;
    else if (!strcmp(gs, "NODE_OFFLINE")) l = Light::YELLOW_BLINK;
    if (!sens.dhtOk) l = Light::RED_BLINK;  // sensor fault overrides
    trafficSet(l);

    // alert LED: same idea as Watering_System_gateway (dry soil or DHT error)
    alertLedSet(!sens.dhtOk || sens.soilPct < irr.minSoil());
    displayTick(now);

    if (lastLcdPageMs && now - lastLcdPageMs < LCD_PAGE_MS) return;
    lastLcdPageMs = now;
    char l0[17], l1[17], next[40];
    switch (lcdPage) {
        case 0:
            if (sens.dhtOk) snprintf(l0, sizeof(l0), "T%.1f H%.0f S%d%%", sens.tempC, sens.humidity, sens.soilPct);
            else snprintf(l0, sizeof(l0), "DHT ERR  S%d%%", sens.soilPct);
            snprintf(l1, sizeof(l1), "%-8s Pump %s", modeName(irr.mode()), irr.pumpOn() ? "ON" : "OFF");
            break;
        case 1:
            if (sens.luxOk) snprintf(l0, sizeof(l0), "Lux %d", (int)sens.lux);
            else snprintf(l0, sizeof(l0), "Lux --");
            irr.nextIrrigationText(next, sizeof(next), localNow());
            snprintf(l1, sizeof(l1), "%s", next);
            break;
        default:
            snprintf(l0, sizeof(l0), "WiFi %s MQTT %s", WiFi.status() == WL_CONNECTED ? "OK" : "--",
                     coreiot::connected() ? "OK" : "--");
            if (WiFi.status() == WL_CONNECTED) snprintf(l1, sizeof(l1), "%s", WiFi.localIP().toString().c_str());
            else snprintf(l1, sizeof(l1), "FW %s", FW_VERSION);
            break;
    }
    lcdShow(l0, l1);
    lcdPage = (lcdPage + 1) % 3;
}

void webStatus(JsonDocument &d) {
    fillHubTelemetry(d, true);
    d["mqtt"] = coreiot::connected();
    d["min_soil"] = irr.minSoil();
    d["max_soil"] = irr.maxSoil();
}

bool webMode(const char *m) { return cmdMode(m); }

}  // namespace

void setup() {
    // relay OFF before anything else, so a reboot never starts the pump
    pinMode(PIN_RELAY, OUTPUT);
    digitalWrite(PIN_RELAY, RELAY_ACTIVE_LOW ? HIGH : LOW);
    pinMode(PIN_BUTTON, INPUT_PULLUP);

    Serial.begin(115200);
    delay(300);
    Serial.printf("\n[BOOT] Smart Garden hub %s %s\n", FW_TITLE, FW_VERSION);

    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setTimeOut(20);
    displayBegin();
    lcdShow("Smart Garden", "FW " FW_VERSION);
    sensorsBegin();

    prefs.begin("sghub", false);
    const uint8_t savedMode = prefs.getUChar("mode", (uint8_t)Mode::AUTO);
    irr.setMode(savedMode <= (uint8_t)Mode::AI ? (Mode)savedMode : Mode::AUTO, millis());
    irr.setThresholds(DEFAULT_MIN_SOIL, DEFAULT_MAX_SOIL);
    lastPublishedMode = irr.mode();

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    lastWifiTryMs = millis();
    configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");

    coreiot::Handlers h;
    h.rpc = onRpc;
    h.attributes = onAttributes;
    h.gatewayRpc = onGatewayRpc;
    h.connected = onMqttConnected;
    coreiot::begin(COREIOT_HOST, COREIOT_PORT, COREIOT_TOKEN, h);
    ota::begin(COREIOT_HOST, COREIOT_TOKEN);
    node1::begin(TASMOTA_HOST, TASMOTA_PASSWORD);
    n1 = node1::snapshot();
    web::begin(webStatus, cmdPump, webMode);
    Serial.printf("[BOOT] mode=%s min=%d max=%d\n", modeName(irr.mode()), irr.minSoil(), irr.maxSoil());
}

void loop() {
    const uint32_t now = millis();

    handleWifi(now);
    sensorsUpdate(now, sens);
    irr.tick(now, sens, localNow());
    applyRelay();
    handleButton(now);

    coreiot::loop(now);
    publishEvents();
    handleNode1();
    handleTelemetry(now);
    handleDisplay(now);
    web::loop();

    if (ota::pending() && WiFi.status() == WL_CONNECTED) {
        // never leave the pump running while flashing
        if (irr.pumpOn()) cmdPump(false);
        applyRelay();
        lcdShow("OTA update...", "do not power off");
        ota::run();  // reboots on success
    }
    delay(5);
}
