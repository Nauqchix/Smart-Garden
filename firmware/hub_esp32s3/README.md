# Node 2 hub firmware — ESP32-S3 DevKitC-1

Firmware for the CoreIOT device **`sg-hub`**. It follows [`coreiot/DEVICE_CONTRACT.md`](../../coreiot/DEVICE_CONTRACT.md),
so the **Smart Garden** dashboard works without changes.

Board: the ESP32-S3 DevKitC-1 from `Watering_System_gateway` (same pins for soil / DHT11 / relay / LCD / LED).

## Wiring

| Module | Pin | Notes |
|---|---|---|
| Soil moisture (capacitive) AO | GPIO14 | dry 4095 / wet 1200 (`config.h`) |
| DHT11 DATA | GPIO3 | |
| Pump relay IN | GPIO4 | active-LOW (`RELAY_ACTIVE_LOW`) |
| LCD 16x2 I2C SDA / SCL | GPIO8 / GPIO9 | address auto-detected (0x27 / 0x3F / 0x21) |
| BH1750 (GY-302) SDA / SCL | GPIO8 / GPIO9 | same bus, address 0x23 |
| Alert LED | GPIO20 | GPIO20 is native-USB D+: flash and monitor through the **UART** USB port |
| 7-seg 74HC595 SDI / SCLK / LOAD | GPIO5 / GPIO6 / GPIO7 | shows soil %. Wrong segments → flip `SEG_COMMON_ANODE`, digits swapped → `SEG_SWAP_DIGITS` |
| Traffic light R / Y / G | GPIO15 / GPIO16 / GPIO17 | garden state (below) |
| Push button (optional) | GPIO18 → GND | toggles the pump (manual) |

Traffic light: green = normal, green blinking = watering, yellow = soil below `min_soil`,
yellow blinking = Node 1 offline, red = heat stress (≥ 38 °C), red blinking = DHT11 error.

## Build & flash

1. Copy `include/secrets.example.h` to `include/secrets.h` and fill in Wi-Fi, the **sg-hub access token**
   (CoreIOT → Devices → sg-hub → Copy access token) and the Tasmota IP (`TASMOTA_HOST`, `""` to disable Node 1).
2. Build and upload:
   ```powershell
   pio run -e esp32s3 -t upload
   pio device monitor -b 115200
   ```
3. Serial should show `[MQTT] connected`, `[ATTR] min_soil=40 max_soil=80`, and `[NODE1] polling Tasmota at ...`.
4. The LCD 3rd page shows the hub IP: open `http://<ip>/` for the local web page (T07).

## Node 1 (Tasmota)

Nothing to flash: the hub polls `Status 10` (DHT11, INA219) and `Status 11` (relay, Wi-Fi) over HTTP and
forwards them to `sg-field-node` with the CoreIOT gateway API. The dashboard's *Node 1 relay* switch sends
`setRelay`, which the hub turns into `Power1 On/Off`. Give the Tasmota node a fixed IP (DHCP reservation).

## OTA (T14)

1. Change `-D FW_VERSION=\"2.0.1\"` in `platformio.ini`, build, take `.pio/build/esp32s3/firmware.bin`.
2. CoreIOT → OTA updates → add package: title `sg-hub`, version `2.0.1`, upload the `.bin`, checksum SHA-256.
3. Assign it to `sg-hub` (or to the SG Hub ESP32-S3 profile). The hub downloads it, checks SHA-256,
   reports `DOWNLOADING → DOWNLOADED → VERIFIED → UPDATING`, reboots and reports `UPDATED`.

## Code layout

| File | Role |
|---|---|
| `src/main.cpp` | glue: Wi-Fi, loop, RPC/attribute handlers, telemetry, display logic |
| `src/irrigation.*` | modes, priorities, AUTO midpoint stop, schedule slots, AI mode (no Arduino calls) |
| `src/coreiot.*` | MQTT: telemetry, RPC, shared attributes, gateway API |
| `src/node1_tasmota.*` | background task talking to the Tasmota node |
| `src/ota.*` | CoreIOT OTA over HTTPS |
| `src/sensors.*`, `src/display.*`, `src/web_local.*` | hardware drivers and the local web page |
| `include/config.h` | pins, timings, defaults |
| `include/ai_model.h` | AI-mode decision (replace with the TinyML export) |

`include/tinyml_model.h` belongs to the old ESP-NOW design and is no longer used.
