# Node 2 Hub Firmware — ESP32-S3 UNO N16R8

Firmware for the CoreIOT device **`sg-hub`**. Follows [`coreiot/DEVICE_CONTRACT.md`](../../coreiot/DEVICE_CONTRACT.md).

> Match the **`IO6` / `IO8` / `IO9`** GPIO labels printed on the ESP32-S3 UNO board (not classic `D6`/`D8`/`D9` silkscreen numbers), and avoid `GPIO35–37` (reserved for N16R8 Octal PSRAM).

## Wiring (ESP32-S3 Hub)

| Module | ESP32-S3 Pin | Notes |
|---|---|---|
| DHT22 DATA | `GPIO6` | 3.3V supply (`4.7k–10k` pull-up if bare 4-pin sensor) |
| LCD 16x2 I2C (`SDA / SCL`) | `GPIO8 / GPIO9` | 5V supply; address auto-detected (`0x27 / 0x3F / 0x21`) |
| BH1750 (GY-302, `SDA / SCL`) | `GPIO8 / GPIO9` | 3.3V supply; shared I2C bus, address `0x23` (`ADDR` to GND or floating) |
| Onboard RGB NeoPixel | `GPIO48` | Status indicator (`GREEN` normal, `BLUE` flood risk, `YELLOW` dry/offline, `RED` heat/DHT error) |

Soil moisture, rain/water level, and the pump relay are connected to **Node 1 (`firmware/node_field_c3` — ESP32-C3 SuperMini)** and exchanged wirelessly over bidirectional **ESP-NOW (`T06`)**.

## Build & Flash

1. Copy `include/secrets.example.h` to `include/secrets.h` and fill in your 2.4 GHz Wi-Fi and **`sg-hub` CoreIOT access token**.
2. Build and upload:
   ```powershell
   pio run -e esp32s3 -t upload
   pio device monitor -b 115200
   ```
3. Note the **`STA MAC`** printed in Serial Monitor, paste it into `HUB_MAC` in `firmware/node_field_c3/include/config.h`, then flash `node_field_c3`. The C3 detects the hub's Wi-Fi channel automatically.
4. Open `http://<hub-ip>/` (shown on LCD page 3) for the local Web Server (`T07`).

## OTA (`T14`)

1. Change `-D FW_VERSION=\"2.0.1\"` in `platformio.ini`, build, and take `.pio/build/esp32s3/firmware.bin`.
2. In **CoreIOT → OTA Updates → Add Package**: title `sg-hub`, version `2.0.1`, upload `.bin`, checksum `SHA256`.
3. Assign to `sg-hub`. The hub downloads over HTTPS, verifies SHA-256, reboots, and reports `UPDATED`.
