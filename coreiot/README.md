# CoreIOT Configuration (`T01`, `T11`, `T12`, `T13`, `T14`)

This folder holds the authoritative device contract, exported dashboards, and RuleChain backups for CoreIOT (`app.coreiot.io`).

## 1. Device Profiles & Contract
See [`DEVICE_CONTRACT.md`](DEVICE_CONTRACT.md) for full JSON payloads, RPC methods, Shared Attributes, Gateway API topics, and Alarm rules:
- **`sg-hub`** (`ESP32-S3 DevKitC-1`): Direct MQTT (`v1/devices/me/telemetry`, `v1/devices/me/rpc/request/+`, `v1/devices/me/attributes`) + Gateway API (`v1/gateway/*`).
- **`sg-field-node`** (`ESP32-C3` Tasmota): Bridged through `sg-hub` via `v1/gateway/connect`, `v1/gateway/telemetry`, and `v1/gateway/rpc`.

## 2. Dashboard (`T11`)
- Import [`dashboards/smart_garden.json`](dashboards/smart_garden.json) into CoreIOT → **Dashboards**.
- Bind the dashboard entity aliases to your `sg-hub` and `sg-field-node` devices.

## 3. RuleChain (`T12`) & Alarms (`T13`)
- Configure the **Device Profile Alarm Rules (`T13`)** listed in Section 3 of `DEVICE_CONTRACT.md` (`Dry Soil`, `Heat Stress`, `DHT Sensor Error`, `Node 1 Offline`, `Over Current`).
- Build and export your **Smart Garden RuleChain (`T12`)** (e.g., forwarding alarm notifications / handling automated threshold actions) to `coreiot/rulechains/`.

## 4. OTA Firmware Update (`T14`)
1. Flash initial firmware `v2.0.0` via UART USB (`board_build.partitions = min_spiffs.csv`).
2. Bump `-D FW_VERSION=\"2.0.1\"` in `firmware/hub_esp32s3/platformio.ini` and build `.pio/build/esp32s3/firmware.bin`.
3. In **CoreIOT → OTA Updates → Add Package**: set Title `sg-hub`, Version `2.0.1`, upload `firmware.bin`, select `SHA256` checksum.
4. Assign the package to `sg-hub` → the ESP32-S3 downloads over HTTPS, verifies SHA-256, flashes, reboots, and reports `UPDATED` (`fw_version = 2.0.1`).
