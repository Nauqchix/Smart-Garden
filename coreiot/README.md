# CoreIOT Configuration (`T11`, `T12`, `T13`, `T14`)

This folder holds the authoritative device contract, dashboard template, and RuleChain backups for CoreIOT (`app.coreiot.io`).

## 1. Device Profiles & Contract
See [`DEVICE_CONTRACT.md`](DEVICE_CONTRACT.md) for JSON payloads, RPC methods, Shared Attributes, Gateway API topics, and Alarm rules:
- **`sg-hub`** (`ESP32-S3 DevKitC-1`): Direct MQTT (`v1/devices/me/telemetry`, `v1/devices/me/rpc/request/+`, `v1/devices/me/attributes`) + Gateway API (`v1/gateway/*`).
- **`sg-field-node`** (`ESP32-C3 SuperMini`): Bridged through `sg-hub` over bidirectional ESP-NOW (`v1/gateway/connect`, `v1/gateway/telemetry`, `v1/gateway/rpc`).

## 2. Dashboard (`T11`)
- Import [`dashboards/smart_garden.json`](dashboards/smart_garden.json) into CoreIOT → **Dashboards**.
- Bind the dashboard entity aliases to your `sg-hub` and `sg-field-node` devices, and map telemetry widgets to `soil_pct`, `temperature`, `humidity`, `lux`, `rain_pct`, `relay_on`, and `garden_state`.

## 3. RuleChain (`T12`) & Alarms (`T13`)
- Configure the **Device Profile Alarm Rules (`T13`)** in Section 3 of `DEVICE_CONTRACT.md`: `sg-hub` profile → `Dry Soil`, `Heat Stress`, `DHT Sensor Error`, `Node 1 Offline`; `sg-field-node` profile → `Flood Risk`.
- Import [`rulechains/smart_garden_rules.json`](rulechains/smart_garden_rules.json) (**Rule chains → Import**) and set it as the default rule chain of both device profiles. Besides saving telemetry and routing RPCs it runs two smart rules (`T12`), each logging what it did to the `rule_action` telemetry key of its device:
  - **Dry-soil rescue** (`sg-hub`): hub in `MANUAL`, pump off and `soil_pct < 20` → RPC `setMode("AUTO")`, at most once every 30 min.
  - **Rain interlock** (`sg-field-node`): pump on and `rain_pct >= 50` → gateway RPC `setRelay(false)`, at most once every 15 s. The hub already stops `AUTO`/`SCHEDULE`/`AI` runs on rain but keeps `MANUAL` runs going; this rule covers those too.

## 4. OTA Firmware Update (`T14`)
1. Flash initial firmware `v2.0.0` (`board_build.partitions = min_spiffs.csv`).
2. Bump `-D FW_VERSION=\"2.0.1\"` in `firmware/hub_esp32s3/platformio.ini` and build `.pio/build/esp32s3/firmware.bin`.
3. In **CoreIOT → OTA Updates → Add Package**: set Title `sg-hub`, Version `2.0.1`, upload `firmware.bin`, select `SHA256` checksum.
4. Assign the package to `sg-hub` → the ESP32-S3 downloads over HTTPS, verifies SHA-256, flashes, reboots, and reports `UPDATED` (`fw_version = 2.0.1`).
