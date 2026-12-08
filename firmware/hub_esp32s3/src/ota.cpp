#include "ota.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFiClientSecure.h>
#include <mbedtls/sha256.h>

#include "config.h"
#include "coreiot.h"

namespace ota {
namespace {
const char *host = "";
const char *token = "";
String title, version, checksum, algorithm;
size_t size = 0;
bool havePackage = false;
bool isPending = false;
bool reportedUpdated = false;

void report(const char *state, const char *error = nullptr) {
    JsonDocument d;
    d["current_fw_title"] = FW_TITLE;
    d["current_fw_version"] = FW_VERSION;
    if (state) d["fw_state"] = state;
    if (error) d["fw_error"] = error;
    coreiot::telemetry(d);
    Serial.printf("[OTA] %s%s%s\n", state ? state : "report", error ? ": " : "", error ? error : "");
}

String urlEncode(const String &s) {
    String out;
    const char *hex = "0123456789ABCDEF";
    for (size_t i = 0; i < s.length(); ++i) {
        const char c = s[i];
        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += c;
        } else {
            out += '%';
            out += hex[(c >> 4) & 0xF];
            out += hex[c & 0xF];
        }
    }
    return out;
}

void evaluate() {
    if (!havePackage) return;
    if (title == FW_TITLE && version == FW_VERSION) {
        isPending = false;
        if (!reportedUpdated) {  // tells CoreIOT the assigned package is now running
            report("UPDATED");
            reportedUpdated = true;
        }
    } else {
        isPending = true;
        Serial.printf("[OTA] new package %s %s (running %s %s)\n", title.c_str(), version.c_str(), FW_TITLE,
                      FW_VERSION);
    }
}
}  // namespace

void begin(const char *h, const char *t) {
    host = h;
    token = t;
}

void onSharedAttributes(JsonObjectConst a) {
    if (!a["fw_title"].is<const char *>() || !a["fw_version"].is<const char *>()) return;
    title = a["fw_title"].as<const char *>();
    version = a["fw_version"].as<const char *>();
    size = a["fw_size"] | 0;
    checksum = a["fw_checksum"] | "";
    algorithm = a["fw_checksum_algorithm"] | "";
    havePackage = true;
    evaluate();
}

void onConnected() {
    report(nullptr);  // current_fw_title / current_fw_version
}

bool pending() { return isPending; }

void run() {
    isPending = false;
    report("DOWNLOADING");

    WiFiClientSecure client;
    client.setInsecure();  // CoreIOT cert not pinned; integrity is checked with SHA-256 below
    HTTPClient http;
    http.setTimeout(15000);
    String url = String("https://") + host + "/api/v1/" + token + "/firmware?title=" + urlEncode(title) +
                 "&version=" + urlEncode(version);
    if (!http.begin(client, url)) { report("FAILED", "http begin"); return; }
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        http.end();
        report("FAILED", (String("HTTP ") + code).c_str());
        return;
    }
    int len = http.getSize();
    if (len <= 0) len = (int)size;
    if (len <= 0 || !Update.begin((size_t)len)) {
        http.end();
        report("FAILED", "no space for image");
        return;
    }

    const bool useSha = algorithm.equalsIgnoreCase("SHA256") && checksum.length() == 64;
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);

    WiFiClient *stream = http.getStreamPtr();
    uint8_t buf[2048];
    size_t written = 0;
    uint32_t lastData = millis();
    while (written < (size_t)len && millis() - lastData < 15000) {
        const size_t avail = stream->available();
        if (!avail) { delay(2); continue; }
        const int n = stream->readBytes(buf, min(avail, sizeof(buf)));
        if (n <= 0) continue;
        mbedtls_sha256_update(&sha, buf, n);
        if (Update.write(buf, n) != (size_t)n) break;
        written += n;
        lastData = millis();
    }
    http.end();
    uint8_t digest[32];
    mbedtls_sha256_finish(&sha, digest);
    mbedtls_sha256_free(&sha);

    if (written != (size_t)len) {
        Update.abort();
        report("FAILED", "download incomplete");
        return;
    }
    report("DOWNLOADED");
    if (useSha) {
        char hex[65];
        for (int i = 0; i < 32; ++i) sprintf(hex + i * 2, "%02x", digest[i]);
        if (!checksum.equalsIgnoreCase(hex)) {
            Update.abort();
            report("FAILED", "checksum mismatch");
            return;
        }
    }
    report("VERIFIED");
    if (!Update.end(true)) {
        report("FAILED", Update.errorString());
        return;
    }
    report("UPDATING");
    delay(500);
    ESP.restart();
}

}  // namespace ota
