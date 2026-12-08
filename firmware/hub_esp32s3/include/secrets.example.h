#pragma once

// Copy this file to "secrets.h" in the same folder and fill in your values.
// "secrets.h" is git-ignored so credentials are never committed.

#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

#define COREIOT_HOST "app.coreiot.io"
#define COREIOT_PORT 1883
// CoreIOT -> Devices -> sg-hub -> Copy access token
#define COREIOT_TOKEN "YOUR_SG_HUB_ACCESS_TOKEN"

// IP or hostname of the Tasmota Node 1 on the same Wi-Fi. Leave "" to disable Node 1.
#define TASMOTA_HOST "192.168.1.50"
// Tasmota web password (Configuration -> Other -> Web Admin Password). Leave "" if none.
#define TASMOTA_PASSWORD ""
