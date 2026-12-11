#include "node1_espnow.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>

#include "config.h"
#include "protocol.h"

namespace node1 {
namespace {

SemaphoreHandle_t mutex = nullptr;
Node1Data data;
uint8_t peerMac[6] = {0};
bool peerKnown = false;
uint32_t lastRxMs = 0;
uint32_t cmdSeq = 0;

void onRecv(const uint8_t *mac, const uint8_t *raw, int len) {
    if (len != sizeof(FieldTelemetryPacket)) return;

    FieldTelemetryPacket pkt{};
    memcpy(&pkt, raw, sizeof(pkt));
    const uint8_t expected = sgCalcChecksum(
        reinterpret_cast<const uint8_t *>(&pkt), sizeof(pkt) - 1);
    if (pkt.magic != SG_PROTO_MAGIC || pkt.version != SG_PROTO_VERSION ||
        pkt.checksum != expected) {
        return;
    }

    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        data.online = true;
        data.soilRaw = pkt.soil_raw;
        data.soilPct = pkt.soil_pct;
        data.rainRaw = pkt.rain_raw;
        data.rainPct = pkt.rain_pct;
        data.relayOn = (pkt.relay_on != 0);
        data.seq = pkt.seq;
        lastRxMs = millis();

        if (!peerKnown) {
            memcpy(peerMac, mac, 6);
            peerKnown = true;
        }
        xSemaphoreGive(mutex);
    }
}

}  // namespace

void begin() {
    mutex = xSemaphoreCreateMutex();
    if (esp_now_init() != ESP_OK) {
        Serial.println("[ESPNOW] init failed!");
        return;
    }
    esp_now_register_recv_cb(onRecv);
    Serial.printf("[ESPNOW] Hub ready. STA MAC=%s\n", WiFi.macAddress().c_str());
}

void tick(uint32_t nowMs) {
    if (!mutex) return;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (data.online && nowMs - lastRxMs > NODE1_OFFLINE_MS) {
            data.online = false;
            Serial.println("[ESPNOW] Node 1 offline");
        }
        xSemaphoreGive(mutex);
    }
}

Node1Data snapshot() {
    Node1Data copy;
    if (!mutex) return copy;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        copy = data;
        xSemaphoreGive(mutex);
    }
    return copy;
}

bool hasPeer() {
    bool known = false;
    if (!mutex) return false;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        known = peerKnown;
        xSemaphoreGive(mutex);
    }
    return known;
}

bool sendCommand(bool relayOn, bool autoMode) {
    uint8_t target[6] = {0};
    bool ready = false;
    if (mutex && xSemaphoreTake(mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (peerKnown) {
            memcpy(target, peerMac, 6);
            ready = true;
        }
        xSemaphoreGive(mutex);
    }
    if (!ready) return false;

    if (!esp_now_is_peer_exist(target)) {
        esp_now_peer_info_t peer{};
        memcpy(peer.peer_addr, target, 6);
        // channel 0 = "whatever the radio is on now". A fixed WiFi.channel() went stale as
        // soon as the hub's Wi-Fi changed channel (reconnect / AP channel change) and every
        // command then failed with "Peer channel is not equal to the home channel".
        peer.channel = 0;
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = false;
        if (esp_now_add_peer(&peer) != ESP_OK) {
            Serial.println("[ESPNOW] Failed to add C3 peer");
            return false;
        }
    }

    FieldCommandPacket cmd{};
    cmd.magic = SG_PROTO_MAGIC;
    cmd.version = SG_PROTO_VERSION;
    cmd.seq = ++cmdSeq;
    cmd.relay_cmd = relayOn ? 1 : 0;
    cmd.auto_mode = autoMode ? 1 : 0;
    cmd.checksum = sgCalcChecksum(
        reinterpret_cast<const uint8_t *>(&cmd), sizeof(cmd) - 1);

    const esp_err_t res = esp_now_send(
        target, reinterpret_cast<const uint8_t *>(&cmd), sizeof(cmd));
    // failures are retried every RELAY_RETRY_MS: log them at most every 5 s
    static uint32_t lastErrLogMs = 0;
    if (res == ESP_OK || millis() - lastErrLogMs >= 5000) {
        if (res != ESP_OK) lastErrLogMs = millis();
        Serial.printf("[ESPNOW] TX cmd #%lu relay=%d auto=%d -> %s\n",
                      static_cast<unsigned long>(cmd.seq), cmd.relay_cmd, cmd.auto_mode,
                      res == ESP_OK ? "OK" : esp_err_to_name(res));
    }
    return res == ESP_OK;
}

}  // namespace node1
