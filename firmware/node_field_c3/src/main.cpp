#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "config.h"
#include "protocol.h"

namespace {

volatile bool targetRelayOn = false;
volatile bool autoMode = true;
volatile bool pendingCommand = false;
volatile int8_t lastSendAck = -1;  // -1: pending, 1: success, 0: fail

bool currentRelayOn = false;
uint32_t txSeq = 0;
unsigned long lastSendMs = 0;
bool sendNow = false;  // report right after a command so the hub learns the new relay state

Preferences prefs;
uint8_t wifiChannel = WIFI_CHANNEL;  // channel currently used for ESP-NOW
uint8_t failStreak = 0;              // consecutive packets the hub did not ACK
uint32_t lastHubSeenMs = 0;          // last ACK or command from the hub

void setChannel(uint8_t ch) {
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
    wifiChannel = ch;
}

// Send to the hub and wait for the radio's result: 1 = hub ACKed, 0 = no ACK, -1 = send error/timeout.
int8_t sendToHub(const FieldTelemetryPacket &pkt) {
    lastSendAck = -1;
    if (esp_now_send(HUB_MAC, reinterpret_cast<const uint8_t *>(&pkt), sizeof(pkt)) != ESP_OK) return -1;
    const uint32_t start = millis();
    while (lastSendAck == -1 && millis() - start < ACK_TIMEOUT_MS) delay(1);
    return lastSendAck;
}

void rememberChannel() {
    if (prefs.getUChar("ch", 0) != wifiChannel) prefs.putUChar("ch", wifiChannel);
}

// Try every channel until the hub ACKs. Returns true and stays on that channel if found.
bool findHubChannel(const FieldTelemetryPacket &pkt) {
    const uint8_t start = wifiChannel;
    Serial.printf("[C3] Hub not answering on channel %u -> scanning 1..%u\n", start, MAX_WIFI_CHANNEL);
    for (uint8_t i = 1; i <= MAX_WIFI_CHANNEL; ++i) {
        const uint8_t ch = (start + i - 1) % MAX_WIFI_CHANNEL + 1;  // start+1 ... wraps ... start
        setChannel(ch);
        if (sendToHub(pkt) == 1) {
            Serial.printf("[C3] Hub found on channel %u\n", ch);
            rememberChannel();
            return true;
        }
    }
    setChannel(start);
    Serial.println("[C3] Hub not found on any channel (hub off?) - retrying next cycle");
    return false;
}

void applyRelay(bool on) {
    currentRelayOn = on;
    const uint8_t level = RELAY_ACTIVE_LOW ? (on ? LOW : HIGH) : (on ? HIGH : LOW);
    digitalWrite(PIN_RELAY, level);
}

int readAveragedAdc(uint8_t pin, uint8_t samples = 8) {
    uint32_t total = 0;
    for (uint8_t i = 0; i < samples; ++i) {
        total += analogRead(pin);
        delay(2);
    }
    return static_cast<int>(total / samples);
}

uint8_t mapClampedPct(int raw, int rawZeroPct, int rawHundredPct) {
    long pct = map(raw, rawZeroPct, rawHundredPct, 0, 100);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return static_cast<uint8_t>(pct);
}

bool isBroadcastMac(const uint8_t *mac) {
    for (int i = 0; i < 6; ++i) {
        if (mac[i] != 0xFF) return false;
    }
    return true;
}

void onDataSent(const uint8_t * /*mac*/, esp_now_send_status_t status) {
    const bool ok = (status == ESP_NOW_SEND_SUCCESS);
    lastSendAck = ok ? 1 : 0;
    digitalWrite(PIN_LED, ok ? LOW : HIGH);
}

void onDataRecv(const uint8_t * /*mac*/, const uint8_t *data, int len) {
    if (len != sizeof(FieldCommandPacket)) return;

    FieldCommandPacket cmd{};
    memcpy(&cmd, data, sizeof(cmd));

    const uint8_t expected = sgCalcChecksum(
        reinterpret_cast<const uint8_t *>(&cmd), sizeof(cmd) - 1);
    if (cmd.magic != SG_PROTO_MAGIC || cmd.version != SG_PROTO_VERSION ||
        cmd.checksum != expected) {
        return;
    }

    targetRelayOn = (cmd.relay_cmd != 0);
    autoMode = (cmd.auto_mode != 0);
    pendingCommand = true;
}

void initEspNow() {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);  // Required for ESP32-C3 SuperMini ceramic antenna RF stability
    WiFi.disconnect();

    // start on the last channel that reached the hub; WIFI_CHANNEL on a fresh board
    prefs.begin("sgc3", false);
    uint8_t startCh = prefs.getUChar("ch", WIFI_CHANNEL);
    if (startCh < 1 || startCh > MAX_WIFI_CHANNEL) startCh = WIFI_CHANNEL;
    setChannel(startCh);

    uint8_t actualCh = 0;
    wifi_second_chan_t secondCh = WIFI_SECOND_CHAN_NONE;
    esp_wifi_get_channel(&actualCh, &secondCh);

    Serial.print("[C3] STA MAC: ");
    Serial.println(WiFi.macAddress());
    Serial.printf("[C3] Wi-Fi Channel: %u (auto-detects the hub's channel)\n", actualCh);

    if (esp_now_init() != ESP_OK) {
        Serial.println("[C3] ESP-NOW init failed!");
        return;
    }

    esp_now_register_send_cb(onDataSent);
    esp_now_register_recv_cb(onDataRecv);

    esp_now_peer_info_t peer{};
    memcpy(peer.peer_addr, HUB_MAC, 6);
    peer.channel = 0;  // Use active interface channel
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    if (esp_now_add_peer(&peer) != ESP_OK) {
        Serial.println("[C3] Failed to add ESP32-S3 peer.");
    } else if (isBroadcastMac(HUB_MAC)) {
        Serial.println("[C3] Warning: HUB_MAC is broadcast FF:FF:FF:FF:FF:FF. Update config.h!");
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(500);

    pinMode(PIN_RELAY, OUTPUT);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, HIGH);
    applyRelay(false);

    analogReadResolution(12);
    analogSetPinAttenuation(PIN_SOIL, ADC_11db);
    analogSetPinAttenuation(PIN_RAIN, ADC_11db);

    initEspNow();
    Serial.println("[C3] Field Node ready.");
}

void loop() {
    if (pendingCommand) {
        pendingCommand = false;
        lastHubSeenMs = millis();
        applyRelay(targetRelayOn);
        sendNow = true;
        Serial.printf("[C3] Command received -> Relay=%s, Auto=%s\n",
                      currentRelayOn ? "ON" : "OFF",
                      autoMode ? "YES" : "NO");
    }

    const unsigned long now = millis();
    if (sendNow || now - lastSendMs >= SEND_INTERVAL_MS) {
        sendNow = false;
        lastSendMs = now;

        const int soilRaw = readAveragedAdc(PIN_SOIL);
        const int rainRaw = readAveragedAdc(PIN_RAIN);

        const uint8_t soilPct = mapClampedPct(soilRaw, SOIL_DRY_RAW, SOIL_WET_RAW);
        const uint8_t rainPct = mapClampedPct(rainRaw, RAIN_DRY_RAW, RAIN_WET_RAW);

        // Local safety fail-safe: force Relay OFF if heavy rain is detected in automatic mode.
        if (autoMode && rainPct >= RAIN_FAILSAFE_PCT && currentRelayOn) {
            applyRelay(false);
            Serial.println("[C3] Fail-safe: Heavy rain detected -> Relay forced OFF");
        }
        // Hub-lost fail-safe: never leave the pump running without a controller.
        if (currentRelayOn && now - lastHubSeenMs >= HUB_LOST_RELAY_OFF_MS) {
            applyRelay(false);
            Serial.println("[C3] Fail-safe: hub silent for 60 s -> Relay forced OFF");
        }

        FieldTelemetryPacket pkt{};
        pkt.magic = SG_PROTO_MAGIC;
        pkt.version = SG_PROTO_VERSION;
        pkt.seq = ++txSeq;
        pkt.soil_raw = static_cast<uint16_t>(soilRaw);
        pkt.soil_pct = soilPct;
        pkt.rain_raw = static_cast<uint16_t>(rainRaw);
        pkt.rain_pct = rainPct;
        pkt.relay_on = currentRelayOn ? 1 : 0;
        pkt.checksum = sgCalcChecksum(
            reinterpret_cast<const uint8_t *>(&pkt), sizeof(pkt) - 1);

        int8_t ack;
        if (failStreak >= SCAN_AFTER_FAILS) {
            ack = findHubChannel(pkt) ? 1 : 0;
        } else {
            ack = sendToHub(pkt);
        }
        if (ack == 1) {
            failStreak = 0;
            lastHubSeenMs = millis();
        } else if (failStreak < 255) {
            ++failStreak;
        }

        const char *ackStr = (ack == 1) ? "OK" : (ack == 0 ? "FAIL" : "ERR");
        Serial.printf("[C3] #%lu | Soil=%u%% (%d) Rain=%u%% (%d) Relay=%s | ch=%u ack=%s\n",
                      static_cast<unsigned long>(pkt.seq),
                      soilPct, soilRaw,
                      rainPct, rainRaw,
                      currentRelayOn ? "ON" : "OFF",
                      wifiChannel,
                      ackStr);
    }

    delay(20);
}
