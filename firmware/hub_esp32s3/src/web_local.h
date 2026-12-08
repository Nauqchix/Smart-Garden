#pragma once

// On-device web server (T07): http://<hub-ip>/ shows live status and lets you switch the pump and
// irrigation mode over the LAN, without the cloud.

#include <ArduinoJson.h>

namespace web {

using StatusFn = void (*)(JsonDocument &out);
using PumpFn = bool (*)(bool on);
using ModeFn = bool (*)(const char *mode);

void begin(StatusFn status, PumpFn pump, ModeFn mode);
void loop();

}  // namespace web
