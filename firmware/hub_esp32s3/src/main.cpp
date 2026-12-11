// Smart Garden - Node 2 Hub (ESP32-S3 DevKit)
// Contract: coreiot/DEVICE_CONTRACT.md (device sg-hub, gateway for sg-field-node)
//
//  Hub sensors    : DHT22 (GPIO6), BH1750 (I2C 0x23)
//  Hub display    : LCD 16x2 I2C (SDA=GPIO8, SCL=GPIO9) + Onboard NeoPixel (GPIO48)
//  Field Node (C3): Soil, Rain & Pump Relay bridged via bidirectional ESP-NOW (T06)
//  Cloud          : CoreIOT MQTT telemetry / RPC / shared attributes / gateway / HTTPS OTA
//  Local          : Web server on port 80 (T07)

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
#include "node1_espnow.h"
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

bool lastSentRelayCmd = false;
bool lastSentAutoMode = true;
bool relaySyncInit = false;
uint32_t lastRelayTxMs = 0;

bool lastPublishedPump = false;
Mode lastPublishedMode = Mode::AUTO;
bool stateDirty = true;
bool gwChildConnected = false;
bool wifiPrinted = false;
uint32_t lastN1Seq = 0;
bool lastN1Online = false;
bool lastN1Relay = false;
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
    if (sens.rainPct >= FLOOD_RAIN_PCT) return "FLOOD_RISK";
    if (irr.pumpOn()) return "WATERING";
    if (sens.dhtOk && sens.tempC >= HEAT_STRESS_C) return "HEAT_STRESS";
    if (n1.online && sens.soilPct < irr.minSoil()) return "NEED_WATER";
    if (!n1.online) return "NODE_OFFLINE";
    return "NORMAL";
}

// Keeps the C3 relay equal to irr.pumpOn().
//  - new state (pump/mode changed) or a forced send: send now, retry every RELAY_RETRY_MS
//    while the radio refuses it (before: retried every 5 ms loop and flooded the log)
//  - the C3 reports its real relay state every 2 s: if that still differs from the hub
//    (packet lost, C3 rebooted, C3 hub-lost fail-safe) resend every RELAY_RESYNC_MS.
//    Before, a lost command was never repeated and the relay stayed wrong until the next
//    state change, so the dashboard showed AUTO/WATERING with the relay OFF.
void syncRelayToNode1(bool force = false) {
    const bool desiredRelay = irr.pumpOn();
    const bool isAuto = irr.mode() != Mode::MANUAL;
    if (!node1::hasPeer()) return;
    const uint32_t now = millis();
    const bool changed = !relaySyncInit || desiredRelay != lastSentRelayCmd || isAuto != lastSentAutoMode;
    const bool mismatch = n1.online && n1.relayOn != desiredRelay;
    if (!force) {
        if (changed) {
            if (lastRelayTxMs && now - lastRelayTxMs < RELAY_RETRY_MS) return;
        } else if (mismatch) {
            if (now - lastRelayTxMs < RELAY_RESYNC_MS) return;
        } else {
            return;
        }
    }
    lastRelayTxMs = now;
    if (node1::sendCommand(desiredRelay, isAuto)) {
        lastSentRelayCmd = desiredRelay;
        lastSentAutoMode = isAuto;
        relaySyncInit = true;
    }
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

// ---------------------------------------------------------------- commands (RPC / web)
bool cmdPump(bool on) {
    irr.manual(on, millis(), sens.soilPct);
    syncRelayToNode1(true);
    stateDirty = true;
    return irr.pumpOn() == on;
}

bool cmdMode(const char *name) {
    Mode m;
    if (!parseMode(name, m)) return false;
    irr.setMode(m, millis());
    syncRelayToNode1(true);
    saveMode();
    stateDirty = true;
    Serial.printf("[MODE] %s\n", modeName(m));
    return true;
}

// ---------------------------------------------------------------- telemetry
void fillHubTelemetry(JsonDocument &d, bool full) {
    char next[40];
    irr.nextIrrigationText(next, sizeof(next), localNow());
    d["relay_on"] = n1.online ? n1.relayOn : irr.pumpOn();
    d["mode"] = modeName(irr.mode());
    d["pump_trigger"] = triggerName(irr.trigger());
    d["next_irrigation"] = next;
    d["garden_state"] = gardenState();
    if (!full) return;
    // Soil/rain come from the C3: only publish live values. While the node is offline
    // (or before its first packet at boot) the keys are omitted, so CoreIOT shows the
    // last real value with an ageing timestamp instead of a fresh stale/0 % reading.
    if (sens.soilOk) {
        d["soil_pct"] = sens.soilPct;
        d["soil_raw"] = sens.soilRaw;
        d["rain_pct"] = sens.rainPct;
    }
    d["dht_ok"] = sens.dhtOk;
    if (sens.dhtOk) {
        d["temperature"] = roundf(sens.tempC * 10) / 10;
        d["humidity"] = (int)roundf(sens.humidity);
    }
    if (sens.luxOk) d["lux"] = (int)roundf(sens.lux);
    d["node1_online"] = n1.online;
    d["fw_version"] = FW_VERSION;
    d["rssi"] = WiFi.RSSI();
    d["uptime_s"] = millis() / 1000;
    d["free_heap"] = ESP.getFreeHeap();
}

void publishNode1() {
    if (!n1.online) return;
    JsonDocument v;
    v["soil_pct"] = n1.soilPct;
    v["soil_raw"] = n1.soilRaw;
    v["rain_pct"] = n1.rainPct;
    v["relay_on"] = n1.relayOn;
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
        coreiot::telemetry(d);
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
        if (!ok) reply["error"] = on ? "refused: higher priority run or flood interlock" : "pump still on";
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
    if (a["rain_stop"].is<int>()) {
        irr.setRainStop(a["rain_stop"].as<int>());
        Serial.printf("[ATTR] rain_stop=%d%%\n", irr.rainStop());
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
    const bool ok = cmdPump(on);
    coreiot::gatewayRpcReply(device, id, ok, ok ? nullptr : "esp-now peer not ready or higher priority active");
}

void onMqttConnected() {
    gwChildConnected = false;
    stateDirty = true;
    lastTelemetryMs = 0;
    JsonDocument attrs;
    attrs["local_ip"] = WiFi.localIP().toString();
    attrs["board"] = "ESP32-S3 DevKitC-1";
    attrs["sta_mac"] = WiFi.macAddress();
    attrs["wifi_channel"] = WiFi.channel();
    coreiot::attributes(attrs);
    ota::onConnected();
}

// ---------------------------------------------------------------- loop pieces
void handleWifi(uint32_t now) {
    if (WiFi.status() == WL_CONNECTED) {
        if (!wifiPrinted) {
            wifiPrinted = true;
            Serial.printf("[WIFI] Connected! IP=%s | Channel=%d | STA MAC=%s\n",
                          WiFi.localIP().toString().c_str(), WiFi.channel(),
                          WiFi.macAddress().c_str());
        }
        return;
    }
    wifiPrinted = false;
    if (lastWifiTryMs && now - lastWifiTryMs < WIFI_RETRY_MS) return;
    lastWifiTryMs = now;
    // status 1 = SSID not found, 4 = connect failed (usually wrong password), 6 = disconnected
    const wl_status_t st = WiFi.status();
    Serial.printf("[WIFI] connecting to %s (last status=%d)\n", WIFI_SSID, (int)st);
    WiFi.disconnect();
    // SSID not found: list what the hub can see (2.4 GHz only), every 6th try
    static uint8_t tries = 0;
    if (st == WL_NO_SSID_AVAIL && (tries++ % 6) == 0) {
        const int n = WiFi.scanNetworks();
        Serial.printf("[WIFI] %s not found. %d network(s) visible:\n", WIFI_SSID, n);
        for (int i = 0; i < n; ++i) {
            Serial.printf("[WIFI]   \"%s\" ch=%d rssi=%d\n", WiFi.SSID(i).c_str(), WiFi.channel(i), WiFi.RSSI(i));
        }
        WiFi.scanDelete();
    }
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

void handleNode1(uint32_t now) {
    node1::tick(now);
    n1 = node1::snapshot();
    sens.soilOk = n1.online;  // automatic irrigation only acts on live field-node data

    if (n1.online) {
        sens.soilRaw = n1.soilRaw;
        sens.soilPct = n1.soilPct;
        sens.rainRaw = n1.rainRaw;
        sens.rainPct = n1.rainPct;
        // C3 confirmed a new relay state: publish relay_on now instead of at the next
        // 5 s telemetry, so the dashboard switch does not show the old state for seconds
        if (n1.relayOn != lastN1Relay) {
            lastN1Relay = n1.relayOn;
            stateDirty = true;
        }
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
        stateDirty = true;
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
        fillHubTelemetry(d, false);
        if (coreiot::telemetry(d)) {
            stateDirty = false;
            lastPublishedPump = irr.pumpOn();
            lastPublishedMode = irr.mode();
        }
    }
}

void handleDisplay(uint32_t now) {
    const char *gs = gardenState();
    Light l = Light::GREEN;
    if (!strcmp(gs, "FLOOD_RISK")) l = Light::BLUE;
    else if (!strcmp(gs, "WATERING")) l = Light::GREEN_BLINK;
    else if (!strcmp(gs, "HEAT_STRESS")) l = Light::RED;
    else if (!strcmp(gs, "NEED_WATER")) l = Light::YELLOW;
    else if (!strcmp(gs, "NODE_OFFLINE")) l = Light::YELLOW_BLINK;
    if (!sens.dhtOk) l = Light::RED_BLINK;
    statusLedSet(l);
    displayTick(now);

    if (lastLcdPageMs && now - lastLcdPageMs < LCD_PAGE_MS) return;
    lastLcdPageMs = now;
    char l0[17], l1[17];
    switch (lcdPage) {
        case 0:
            if (sens.dhtOk) snprintf(l0, sizeof(l0), "T%.1f H%.0f S%d%%", sens.tempC, sens.humidity, sens.soilPct);
            else snprintf(l0, sizeof(l0), "DHT ERR  S%d%%", sens.soilPct);
            snprintf(l1, sizeof(l1), "%-8s Pump %s", modeName(irr.mode()), irr.pumpOn() ? "ON" : "OFF");
            break;
        case 1:
            if (sens.luxOk) snprintf(l0, sizeof(l0), "Lux %d R%d%%", (int)sens.lux, sens.rainPct);
            else snprintf(l0, sizeof(l0), "Lux -- R%d%%", sens.rainPct);
            snprintf(l1, sizeof(l1), "%s %s", gs, n1.online ? "C3OK" : "C3--");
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
    d["rain_stop"] = irr.rainStop();
}

bool webMode(const char *m) { return cmdMode(m); }

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(400);
    Serial.printf("\n[BOOT] Smart Garden Hub %s %s\n", FW_TITLE, FW_VERSION);

    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setTimeOut(20);
    displayBegin();
    lcdShow("Smart Garden", "FW " FW_VERSION);
    sensorsBegin();

    prefs.begin("sghub", false);
    const uint8_t savedMode = prefs.getUChar("mode", (uint8_t)Mode::AUTO);
    irr.setMode(savedMode <= (uint8_t)Mode::AI ? (Mode)savedMode : Mode::AUTO, millis());
    irr.setThresholds(DEFAULT_MIN_SOIL, DEFAULT_MAX_SOIL);
    irr.setRainStop(DEFAULT_RAIN_STOP);
    lastPublishedMode = irr.mode();

    WiFi.mode(WIFI_AP_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    lastWifiTryMs = millis();
    configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");

    node1::begin();

    coreiot::Handlers h;
    h.rpc = onRpc;
    h.attributes = onAttributes;
    h.gatewayRpc = onGatewayRpc;
    h.connected = onMqttConnected;
    coreiot::begin(COREIOT_HOST, COREIOT_PORT, COREIOT_TOKEN, h);
    ota::begin(COREIOT_HOST, COREIOT_TOKEN);
    web::begin(webStatus, cmdPump, webMode);
    Serial.printf("[BOOT] mode=%s min=%d max=%d rain_stop=%d\n", modeName(irr.mode()), irr.minSoil(),
                  irr.maxSoil(), irr.rainStop());
}

void loop() {
    const uint32_t now = millis();

    handleWifi(now);
    sensorsUpdate(now, sens);
    handleNode1(now);
    irr.tick(now, sens, localNow());
    syncRelayToNode1();

    coreiot::loop(now);
    publishEvents();
    handleTelemetry(now);
    handleDisplay(now);
    web::loop();

    if (ota::pending() && WiFi.status() == WL_CONNECTED) {
        if (irr.pumpOn()) cmdPump(false);
        syncRelayToNode1(true);
        lcdShow("OTA update...", "do not power off");
        ota::run();
    }
    delay(5);
}
