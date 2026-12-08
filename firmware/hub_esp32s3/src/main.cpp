#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>
#include <PubSubClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_now.h>

#include "config.h"
#include "protocol.h"
#include "tinyml_model.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "secrets.h not found; falling back to secrets.example.h placeholders."
#include "secrets.example.h"
#endif

namespace {

struct GardenState {
    float tempC = NAN;
    float airHumPct = NAN;
    uint8_t soilPct = 0;
    uint8_t lightPct = 0;
    uint8_t rainPct = 0;
    bool relayOn = false;
    bool autoMode = true;
    AiState aiState = AI_NORMAL;
    bool c3Online = false;
    unsigned long lastC3RxMs = 0;
    uint8_t c3Mac[6] = {0};
    bool hasC3Mac = false;
};

SemaphoreHandle_t stateMutex = nullptr;
GardenState gState;
uint32_t cmdSeq = 0;

DHT dht(PIN_DHT22, DHT22);
LiquidCrystal_I2C *lcd = nullptr;
Adafruit_NeoPixel pixel(1, PIN_NEOPIXEL, NEO_GRB + NEO_KHZ800);
WebServer webServer(80);
WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

void printLcdLine(uint8_t row, const char *text) {
    if (!lcd) return;
    lcd->setCursor(0, row);
    uint8_t col = 0;
    while (col < 16 && *text) {
        lcd->write(*text++);
        ++col;
    }
    while (col < 16) {
        lcd->write(' ');
        ++col;
    }
}

void initLcd() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setTimeOut(20);

    uint8_t detectedAddr = 0;
    for (uint8_t addr : LCD_ADDR_CANDIDATES) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            detectedAddr = addr;
            break;
        }
    }

    if (detectedAddr == 0) {
        Serial.println("[S3] LCD not found at 0x27/0x3F/0x21. Scanning I2C bus:");
        for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
            Wire.beginTransmission(addr);
            if (Wire.endTransmission() == 0) {
                Serial.printf("  - I2C device at 0x%02X\n", addr);
            }
        }
        return;
    }

    Serial.printf("[S3] LCD detected at 0x%02X\n", detectedAddr);
    lcd = new LiquidCrystal_I2C(detectedAddr, 16, 2);
    lcd->init();
    lcd->backlight();
    printLcdLine(0, "SmartGarden");
    char verLine[17];
    snprintf(verLine, sizeof(verLine), "FW v%s", FW_VERSION);
    printLcdLine(1, verLine);
}

void updateNeoPixel(AiState state) {
    uint32_t color = Adafruit_NeoPixel::Color(0, 64, 0);  // NORMAL = Green
    if (state == AI_NEED_WATER) {
        color = Adafruit_NeoPixel::Color(64, 48, 0);  // NEED_WATER = Yellow
    } else if (state == AI_FLOOD_RISK) {
        color = Adafruit_NeoPixel::Color(0, 0, 64);  // FLOOD_RISK = Blue
    } else if (state == AI_HEAT_STRESS) {
        color = Adafruit_NeoPixel::Color(64, 0, 0);  // HEAT_STRESS = Red
    }
    pixel.setPixelColor(0, color);
    pixel.show();
}

void sendCommandToC3(bool relayCmd, bool autoMode) {
    uint8_t targetMac[6]{};
    bool canSend = false;

    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (gState.hasC3Mac) {
            memcpy(targetMac, gState.c3Mac, 6);
            canSend = true;
        }
        xSemaphoreGive(stateMutex);
    }
    if (!canSend) {
        Serial.println("[S3] Cannot send CommandPacket: C3 peer MAC unknown yet.");
        return;
    }

    if (!esp_now_is_peer_exist(targetMac)) {
        esp_now_peer_info_t peer{};
        memcpy(peer.peer_addr, targetMac, 6);
        peer.channel = static_cast<uint8_t>(WiFi.channel());
        peer.encrypt = false;
        esp_now_add_peer(&peer);
    }

    CommandPacket cmd{};
    cmd.magic = PROTOCOL_MAGIC;
    cmd.version = PROTOCOL_VERSION;
    cmd.seq = ++cmdSeq;
    cmd.relay_cmd = relayCmd ? 1 : 0;
    cmd.auto_mode = autoMode ? 1 : 0;
    cmd.checksum = calcChecksum(
        reinterpret_cast<const uint8_t *>(&cmd), sizeof(cmd) - 1);

    const esp_err_t res = esp_now_send(
        targetMac, reinterpret_cast<const uint8_t *>(&cmd), sizeof(cmd));
    Serial.printf("[S3] TX CommandPacket #%lu (relay=%d, auto=%d) -> %s\n",
                  static_cast<unsigned long>(cmd.seq),
                  cmd.relay_cmd, cmd.auto_mode,
                  res == ESP_OK ? "OK" : "ERR");
}

void onEspNowRecv(const uint8_t *mac, const uint8_t *data, int len) {
    if (len != sizeof(SensorPacket)) return;

    SensorPacket pkt{};
    memcpy(&pkt, data, sizeof(pkt));
    const uint8_t expected = calcChecksum(
        reinterpret_cast<const uint8_t *>(&pkt), sizeof(pkt) - 1);
    if (pkt.magic != PROTOCOL_MAGIC || pkt.version != PROTOCOL_VERSION ||
        pkt.checksum != expected) {
        return;
    }

    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gState.soilPct = pkt.soil_pct;
        gState.lightPct = pkt.light_pct;
        gState.rainPct = pkt.rain_pct;
        gState.relayOn = (pkt.relay_on != 0);
        gState.c3Online = true;
        gState.lastC3RxMs = millis();
        if (!gState.hasC3Mac) {
            memcpy(gState.c3Mac, mac, 6);
            gState.hasC3Mac = true;
        }
        xSemaphoreGive(stateMutex);
    }
}

void setupWiFiAndEspNow() {
    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    Serial.print("[S3] Connecting Wi-Fi");
    unsigned long startMs = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startMs < 10000) {
        delay(300);
        Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("[S3] Wi-Fi connected. IP=%s, Channel=%d\n",
                      WiFi.localIP().toString().c_str(), WiFi.channel());
    } else {
        Serial.println("[S3] Wi-Fi not connected yet (offline/local mode).");
    }
    Serial.print("[S3] STA MAC (copy to C3 config.h HUB_MAC): ");
    Serial.println(WiFi.macAddress());

    if (esp_now_init() != ESP_OK) {
        Serial.println("[S3] ESP-NOW init failed!");
        return;
    }
    esp_now_register_recv_cb(onEspNowRecv);
}

void setupWebServer() {
    webServer.on("/", HTTP_GET, []() {
        String html = F(
            "<!doctype html><html><head><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            "<title>Smart Garden Hub</title></head><body>"
            "<h2>Smart Garden Local Dashboard (T07)</h2>"
            "<pre id='s'>Loading...</pre>"
            "<button onclick=\"ctrl('relay',1)\">Pump ON</button> "
            "<button onclick=\"ctrl('relay',0)\">Pump OFF</button> "
            "<button onclick=\"ctrl('auto',1)\">AUTO</button> "
            "<button onclick=\"ctrl('auto',0)\">MANUAL</button>"
            "<script>"
            "async function refresh(){const r=await fetch('/api/status');"
            "document.getElementById('s').textContent=JSON.stringify(await r.json(),null,2);}"
            "async function ctrl(k,v){await fetch('/api/control?'+k+'='+v,{method:'POST'});refresh();}"
            "setInterval(refresh,2000);refresh();"
            "</script></body></html>");
        webServer.send(200, "text/html", html);
    });

    webServer.on("/api/status", HTTP_GET, []() {
        GardenState snap;
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            snap = gState;
            xSemaphoreGive(stateMutex);
        }
        JsonDocument doc;
        doc["temp_c"] = isnan(snap.tempC) ? 0.0f : snap.tempC;
        doc["air_hum_pct"] = isnan(snap.airHumPct) ? 0.0f : snap.airHumPct;
        doc["soil_pct"] = snap.soilPct;
        doc["light_pct"] = snap.lightPct;
        doc["rain_pct"] = snap.rainPct;
        doc["relay_on"] = snap.relayOn;
        doc["auto_mode"] = snap.autoMode;
        doc["ai_state"] = aiStateToString(snap.aiState);
        doc["c3_online"] = snap.c3Online;
        doc["fw_version"] = FW_VERSION;

        String out;
        serializeJson(doc, out);
        webServer.send(200, "application/json", out);
    });

    webServer.on("/api/control", HTTP_POST, []() {
        bool relayCmd = gState.relayOn;
        bool autoCmd = gState.autoMode;
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            if (webServer.hasArg("auto")) {
                gState.autoMode = webServer.arg("auto") == "1";
            }
            if (webServer.hasArg("relay")) {
                gState.autoMode = false;  // Manual override switches off AUTO
                relayCmd = webServer.arg("relay") == "1";
            } else {
                relayCmd = gState.relayOn;
            }
            autoCmd = gState.autoMode;
            xSemaphoreGive(stateMutex);
        }
        sendCommandToC3(relayCmd, autoCmd);
        webServer.send(200, "application/json", "{\"ok\":true}");
    });

    webServer.begin();
    Serial.println("[S3] Local WebServer started on port 80.");
}

void taskSensorsAndLcd(void *) {
    uint8_t page = 0;
    for (;;) {
        const float t = dht.readTemperature();
        const float h = dht.readHumidity();

        GardenState snap;
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            if (!isnan(t) && !isnan(h)) {
                gState.tempC = t;
                gState.airHumPct = h;
            }
            if (gState.c3Online && millis() - gState.lastC3RxMs > C3_OFFLINE_TIMEOUT_MS) {
                gState.c3Online = false;
            }
            gState.aiState = predict_garden_state(
                isnan(gState.tempC) ? 28.0f : gState.tempC,
                isnan(gState.airHumPct) ? 65.0f : gState.airHumPct,
                gState.soilPct, gState.lightPct, gState.rainPct);
            snap = gState;
            xSemaphoreGive(stateMutex);
        }

        updateNeoPixel(snap.aiState);

        // CSV line for `tinyml/collect_data.py`: temp,hum,soil,light,rain,ai_state
        Serial.printf("DATA,%.2f,%.2f,%u,%u,%u,%s\n",
                      isnan(snap.tempC) ? 0.0f : snap.tempC,
                      isnan(snap.airHumPct) ? 0.0f : snap.airHumPct,
                      snap.soilPct, snap.lightPct, snap.rainPct,
                      aiStateToString(snap.aiState));

        char line0[17];
        char line1[17];
        if (page == 0) {
            snprintf(line0, sizeof(line0), "T:%.1fC H:%.0f%%",
                     isnan(snap.tempC) ? 0.0f : snap.tempC,
                     isnan(snap.airHumPct) ? 0.0f : snap.airHumPct);
            snprintf(line1, sizeof(line1), "Soil:%u%% Rain:%u%%",
                     snap.soilPct, snap.rainPct);
        } else if (page == 1) {
            snprintf(line0, sizeof(line0), "AI:%s", aiStateToString(snap.aiState));
            snprintf(line1, sizeof(line1), "Pump:%s %s",
                     snap.relayOn ? "ON " : "OFF",
                     snap.autoMode ? "AUTO" : "MAN ");
        } else {
            snprintf(line0, sizeof(line0), "FW v%s %s",
                     FW_VERSION, snap.c3Online ? "C3:OK" : "C3:--");
            snprintf(line1, sizeof(line1), "%s",
                     WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str()
                                                   : "WiFi: Offline");
        }
        printLcdLine(0, line0);
        printLcdLine(1, line1);
        page = (page + 1) % 3;

        vTaskDelay(pdMS_TO_TICKS(SENSOR_LCD_PERIOD_MS));
    }
}

void taskWebServer(void *) {
    for (;;) {
        webServer.handleClient();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void taskCoreIotAndOta(void *) {
    mqttClient.setServer(COREIOT_HOST, COREIOT_PORT);
    // TODO (T11, T12, T13, T14):
    // 1. Reconnect mqttClient using COREIOT_TOKEN and subscribe to:
    //    - "v1/devices/me/rpc/request/+" (handle setRelay, setMode)
    //    - "v1/devices/me/attributes" and "v2/fw/response/+" (OTA firmware chunks)
    // 2. Publish telemetry JSON to "v1/devices/me/telemetry" every TELEMETRY_PERIOD_MS.
    // 3. Implement CoreIOT OTA download via HTTP/MQTT Update.begin() + Update.writeStream().
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(TELEMETRY_PERIOD_MS));
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(500);

    stateMutex = xSemaphoreCreateMutex();
    dht.begin();
    pixel.begin();
    pixel.show();
    initLcd();

    setupWiFiAndEspNow();
    setupWebServer();

    xTaskCreate(taskSensorsAndLcd, "SensorsLCD", 4096, nullptr, 2, nullptr);
    xTaskCreate(taskWebServer, "WebServer", 4096, nullptr, 1, nullptr);
    xTaskCreate(taskCoreIotAndOta, "CoreIOT_OTA", 6144, nullptr, 1, nullptr);
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
