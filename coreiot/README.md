# CoreIOT Configuration (`T11`, `T12`, `T13`, `T14`)

This folder stores exported JSON backups for CoreIOT Dashboards (`dashboards/`) and RuleChains (`rulechains/`).

## 1. Telemetry & RPC Contract
- **MQTT Broker**: `app.coreiot.io`, Port `1883`
- **Telemetry Topic**: `v1/devices/me/telemetry`
  - Keys: `temp_c`, `air_hum_pct`, `soil_pct`, `light_pct`, `rain_pct`, `relay_on`, `auto_mode`, `ai_state`, `fw_version`, `c3_online`
- **RPC Subscribe Topic**: `v1/devices/me/rpc/request/+`
  - `setRelay` (`params`: `true | false`)
  - `setMode` (`params`: `true | false`)

## 2. Dashboard (`T11`)
- Gauge / Value Cards: `temp_c`, `air_hum_pct`, `soil_pct`, `light_pct`, `rain_pct`
- Time-series Chart: historical trends for all 5 environmental sensors
- Status Indicators: `ai_state`, `c3_online`, `fw_version`
- Control Widgets: Switch controls mapped to `setRelay` and `setMode` RPC methods

## 3. RuleChain (`T12`) & Threshold Alerts (`T13`)
- **Smart Irrigation RuleChain (`T12`)**:
  - `Script Filter`: `auto_mode == true && soil_pct < 35 && rain_pct < 30 && light_pct < 85` → `RPC Call Request` (`setRelay: true`).
  - `Script Filter`: `auto_mode == true && (soil_pct >= 65 || rain_pct >= 50)` → `RPC Call Request` (`setRelay: false`).
- **Threshold Alarms (`T13`)**:
  - Use `Create Alarm` nodes (and optional `REST API Call` for Telegram bot notifications) when `rain_pct >= 70` (*Flood Risk*), `temp_c >= 38` (*Heat Stress*), or `soil_pct <= 20` (*Critical Dry Soil*).

## 4. OTA Firmware Update Guide (`T14`)
1. Flash initial firmware `v1.0.0` via USB (`board_build.partitions = min_spiffs.csv`).
2. Update `-D FW_VERSION=\"1.1.0\"` in `firmware/hub_esp32s3/platformio.ini` and rebuild to generate `.pio/build/esp32s3/firmware.bin`.
3. Open **CoreIOT → OTA Updates → Add Firmware**, set Title (e.g., `SmartGarden_S3`), Version `1.1.0`, and upload `firmware.bin`.
4. Assign the firmware package to your ESP32-S3 device → verify the LCD changes from `FW v1.0.0` to `FW v1.1.0` and CoreIOT reports `UPDATED`.
