#pragma once

// CoreIOT OTA (T14): the server assigns a firmware package to the device and pushes the shared
// attributes fw_title / fw_version / fw_size / fw_checksum(_algorithm). The hub downloads the
// image over HTTPS (GET /api/v1/<token>/firmware?title=..&version=..), checks SHA-256, flashes the
// inactive OTA slot and reboots, reporting fw_state at every step.

#include <ArduinoJson.h>

namespace ota {

void begin(const char *host, const char *token);
void onSharedAttributes(JsonObjectConst attrs);  // feed every shared attribute message
void onConnected();                               // report current_fw_* after each MQTT connect
bool pending();                                   // a new package is waiting
void run();                                       // blocking download + flash + reboot

}  // namespace ota
