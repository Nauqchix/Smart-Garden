# Technical Specification — Smart Garden IoT System

## 1. System Overview & Architecture

The system implements **microclimate monitoring, AI-assisted irrigation / hazard classification, and automated actuation** for a smart garden using a multi-device IoT architecture:
- **Field Node (`ESP32-C3 SuperMini`)**: Deployed near the plant bed; samples soil moisture, ambient light, and rain/water level sensors, and directly drives the **Relay** (water pump/lamp) with a local heavy-rain fail-safe.
- **Central Hub (`ESP32-S3 DevKit`)**: Acts as the central controller; reads the **DHT22** temperature/humidity sensor, displays live metrics on an **I2C 16x2 LCD**, communicates bidirectionally with the Field Node over **ESP-NOW**, runs on-device **TinyML** inference, serves a **local Web Server**, syncs telemetry/RPC with **CoreIOT**, and supports **OTA Firmware Updates**.
- **Cloud & Event Dashboard (`CoreIOT` + `Custom Dashboard`)**: Persists time-series data, renders remote dashboards, executes RuleChain automation, raises threshold alarms, and runs a custom event-detection and SQLite recording dashboard (`N06`).

```mermaid
flowchart LR
    subgraph Field["Field Node (ESP32-C3 SuperMini)"]
        SOIL["Soil Moisture (GPIO0)"] --> C3["ESP32-C3 Mini"]
        LIGHT["Light Sensor (GPIO1)"] --> C3
        RAIN["Rain / Water Level (GPIO3)"] --> C3
        C3 -->|"GPIO4"| RELAY["Relay Module (Pump/Lamp)"]
    end

    C3 <-->|"ESP-NOW 2-Way (SensorPacket / CommandPacket)"| S3

    subgraph Hub["Central Hub (ESP32-S3 DevKit)"]
        DHT["DHT22 (GPIO6)"] --> S3["ESP32-S3 DevKit"]
        S3 -->|"I2C (SDA=8, SCL=9)"| LCD["LCD 16x2 + RGB NeoPixel"]
        S3 --> TML["TinyML Classifier"]
        S3 --> WEB["On-Device Web Server"]
    end

    S3 <-->|"MQTT / Telemetry / RPC / OTA"| CORE["CoreIOT Server"]
    CORE --> RC["RuleChain & Threshold Alarms"]
    WEB <-->|"LAN Polling (or CoreIOT REST)"| DASH["Custom Event Dashboard (SQLite + CSV)"]
```

---

## 2. Technology Elements Mapping & Scoring Plan

Course grading formula:
`Project score = min(8; Σ Technology) + Report (≤ 2) + min(1; Σ Advanced)` (maximum **10 points**).

| Code | Rubric Element | Points | Implementation in This System | Required Evidence (Report & Video) |
|---|---|---:|---|---|
| **T04** | Information inferred by AI (TinyML running on device) | 1.0 | `predict_garden_state()` running on ESP32-S3 classifying 4 states (`NORMAL`, `NEED_WATER`, `FLOOD_RISK`, `HEAT_STRESS`) | Serial logs showing live AI labels + LCD photo/video showing `AI: ...` |
| **T05** | Tooling for data collection, training & exporting TinyML | 1.0 | `tinyml/collect_data.py` records labeled CSV from Serial + `tinyml/train_export.py` trains scikit-learn & exports `tinyml_model.h` | Script output screenshots, test accuracy / classification report, sample CSV |
| **T06** | Wireless communication using ESP-NOW | 1.5 | ESP32-C3 sends `SensorPacket` every 2s to ESP32-S3; ESP32-S3 sends `CommandPacket` to actuate Relay on C3 | Serial logs from both boards + demo showing wireless actuation with no wires between C3 and S3 |
| **T07** | On-device Web Server (self-implemented) | 1.0 | HTTP Web Server on ESP32-S3 displaying all 5 sensor readings, AI state, `AUTO/MANUAL` toggle, and Relay control | Browser screenshots + video clicking Web UI buttons to toggle the physical Relay |
| **T11** | CoreIOT templates, dashboards & remote control | 1.0 | Dashboard displaying gauges, charts, AI state, firmware version, and RPC switches for Relay/Mode | CoreIOT Dashboard screenshots + video toggling Relay from CoreIOT |
| **T12** | CoreIOT RuleChain smart features | 1.0 | In `AUTO` mode: if `soil_pct < 35` and `rain_pct < 30` → RPC `setRelay(true)`; if `rain_pct >= 50` → RPC `setRelay(false)` | RuleChain diagram screenshot + RuleChain debug execution logs |
| **T13** | Alert notifications on threshold exceedance | 0.5 | CoreIOT Alarms (plus optional Telegram/Email) when `rain_pct >= 70`, `temp_c >= 38`, or `soil_pct <= 20` | CoreIOT Alarm table screenshot + notification screenshot |
| **T14** | OTA firmware updates for devices | 2.0 | Build `v1.0.0` and `v1.1.0` with `min_spiffs.csv` partitions; deploy `.bin` from CoreIOT OTA Updates to ESP32-S3 | CoreIOT `UPDATED` status screenshot + video of LCD updating `FW v1.0.0 -> FW v1.1.0` after reboot |
| **N06** | *(Bonus)* Custom-designed dashboard able to detect and record events | 1.0 | `dashboard/app.py` + `static/index.html` polls telemetry, detects threshold/state transitions, logs events to SQLite (`events.db`) & exports CSV | Dashboard UI screenshot + exported CSV log + video showing events recorded live |

> **Technology Total:** `9.0` → capped at **8.0 / 8.0**.  
> **Advanced Bonus:** **1.0 / 1.0** (`N06`).  
> **Report + GitHub + Video:** target **2.0 / 2.0**.

---

## 3. Bidirectional ESP-NOW Protocol (`T06`)

Defined in `firmware/common/protocol.h`:

### 3.1. `SensorPacket` (ESP32-C3 → ESP32-S3, every 2s)
| Field | Type | Description |
|---|---|---|
| `magic` | `uint16_t` | `0x5347` (`"SG"`) packet header marker |
| `version` | `uint8_t` | Protocol version (`1`) |
| `seq` | `uint32_t` | Monotonically increasing sequence number |
| `soil_raw`, `soil_pct` | `uint16_t`, `uint8_t` | Raw 12-bit ADC (0–4095) and mapped soil moisture (0–100%) |
| `light_raw`, `light_pct` | `uint16_t`, `uint8_t` | Raw ADC and mapped light level (0–100%) |
| `rain_raw`, `rain_pct` | `uint16_t`, `uint8_t` | Raw ADC and mapped rain/water level (0–100%) |
| `relay_on` | `uint8_t` | Actual Relay state (`0` = OFF, `1` = ON) |
| `checksum` | `uint8_t` | XOR checksum over all preceding bytes |

### 3.2. `CommandPacket` (ESP32-S3 → ESP32-C3, on state/command change)
| Field | Type | Description |
|---|---|---|
| `magic` | `uint16_t` | `0x5347` |
| `version` | `uint8_t` | `1` |
| `seq` | `uint32_t` | Command sequence number |
| `relay_cmd` | `uint8_t` | `0` = Relay OFF, `1` = Relay ON |
| `auto_mode` | `uint8_t` | `1` = AUTO, `0` = MANUAL |
| `checksum` | `uint8_t` | XOR checksum |

### 3.3. Wi-Fi Channel Synchronization Requirement
- ESP-NOW requires both boards to share the exact same Wi-Fi channel. When **ESP32-S3** connects to a Wi-Fi router in `WIFI_AP_STA` mode, its radio locks onto the router's channel (e.g., `1`, `6`, or `11`).
- **ESP32-C3** (no router connection needed) must set `WIFI_CHANNEL` in `firmware/node_field_c3/include/config.h` to match the router channel printed by ESP32-S3 on boot, and target the ESP32-S3 **STA MAC Address**.

---

## 4. CoreIOT Specification (`T11`, `T12`, `T13`, `T14`)

### 4.1. MQTT Telemetry Keys (published every 5s to `v1/devices/me/telemetry`)
```json
{
  "temp_c": 29.4,
  "air_hum_pct": 68.5,
  "soil_pct": 32,
  "light_pct": 74,
  "rain_pct": 0,
  "relay_on": false,
  "auto_mode": true,
  "ai_state": "NEED_WATER",
  "fw_version": "1.0.0",
  "c3_online": true
}
```

### 4.2. Shared Attributes & Server-Side RPC (`v1/devices/me/rpc/request/+`)
- **Shared Attributes**: `auto_mode` (bool), `soil_dry_thr` (int, default `35`), `rain_wet_thr` (int, default `50`), plus standard OTA attributes (`fw_title`, `fw_version`, `fw_checksum`, `fw_size`).
- **RPC Methods** handled by ESP32-S3:
  - `setRelay`: `{"method": "setRelay", "params": true}` → forwards command to C3 to toggle Relay.
  - `setMode`: `{"method": "setMode", "params": true}` → switches `AUTO` / `MANUAL`.
  - `getStatus`: returns current status JSON.

### 4.3. RuleChain (`T12`) & Threshold Alarms (`T13`)
- **Smart Irrigation RuleChain (`T12`)** when `auto_mode == true`:
  - If `soil_pct < 35` AND `rain_pct < 30` AND `light_pct < 85` → send RPC `setRelay(true)`.
  - If `soil_pct >= 65` OR `rain_pct >= 50` → send RPC `setRelay(false)`.
- **Threshold Alarms (`T13`)**:
  - `rain_pct >= 70` → `CRITICAL` Alarm (*Flood / Heavy Rain Alert*).
  - `temp_c >= 38` → `MAJOR` Alarm (*High Temperature Stress*).
  - `soil_pct <= 20` → `MINOR` Alarm (*Critical Low Soil Moisture*).

### 4.4. OTA Firmware Update Scenario (`T14`)
- ESP32-S3 partition table: `min_spiffs.csv` (dual ~1.9MB OTA app partitions).
- Step 1: Flash `FW_VERSION="1.0.0"` via USB → LCD displays `FW v1.0.0`.
- Step 2: Update `FW_VERSION="1.1.0"` in `firmware/hub_esp32s3/platformio.ini` and build `.pio/build/esp32s3/firmware.bin`.
- Step 3: Upload `.bin` under **CoreIOT → OTA Updates**, assign to the ESP32-S3 device → S3 downloads, flashes, reboots, and displays `FW v1.1.0` while CoreIOT reports `UPDATED`.

---

## 5. TinyML Specification (`T04`, `T05`)

- **5 Input Features**: `[temp_c, air_hum_pct, soil_pct, light_pct, rain_pct]`.
- **4 Target Classes**:
  - `0` — `NORMAL`: Healthy operating range.
  - `1` — `NEED_WATER`: Low soil moisture with no rain detected.
  - `2` — `FLOOD_RISK`: High rain/water level or saturated soil during rain.
  - `3` — `HEAT_STRESS`: High temperature, low air humidity, and intense sunlight.
- **Workflow**:
  1. Collect 300–500 labeled samples across simulated scenarios using `tinyml/collect_data.py`.
  2. Train a `DecisionTreeClassifier` and auto-generate `firmware/hub_esp32s3/include/tinyml_model.h` via `tinyml/train_export.py`.

---

## 6. Local Web Server (`T07`) & Custom Event Dashboard (`N06`)

- **On-device Web Server (`T07`)** on ESP32-S3 port `80`:
  - `GET /`: Lightweight HTML/JS dashboard polling `/api/status` every 2s with `Pump ON`, `Pump OFF`, `AUTO`, and `MANUAL` buttons.
  - `GET /api/status`: JSON snapshot of all telemetry and connection states.
  - `POST /api/control?relay=0|1&auto=0|1`: Local LAN actuation (works even without Internet).
- **Custom Event Detection & Recording Dashboard (`N06`)** (`dashboard/app.py`):
  - FastAPI + SQLite (`events.db`) backend polling live telemetry from either the ESP32-S3 local Web Server or CoreIOT REST API.
  - Detects and records `FLOOD_ALERT`, `HEAT_STRESS_ALERT`, `SOIL_DRY_ALERT`, `AI_STATE_CHANGED`, `PUMP_STATE_CHANGED`, and `FIELD_NODE_OFFLINE` events with severity filtering and CSV export (`/api/events/export`).

---

## 7. Implementation Roadmap (Weeks 10–16)

| Phase | Target Week | Key Deliverables |
|---|---|---|
| **Phase 1: Hardware Bring-up** | Weeks 10–11 | Wire C3 & S3 per `WIRING.md`; verify DHT22, LCD, ADC sensors, and Relay; calibrate dry/wet raw endpoints |
| **Phase 2: 2-Way ESP-NOW (`T06`)** | Weeks 11–12 | Configure `HUB_MAC` & `WIFI_CHANNEL`; verify `SensorPacket` uplink and `CommandPacket` Relay actuation |
| **Phase 3: CoreIOT & OTA (`T11–T14`)** | Weeks 12–13 | Connect MQTT to CoreIOT, build Dashboard & RuleChain, configure Alarms, verify OTA `v1.0.0 -> v1.1.0` |
| **Phase 4: Web Server & TinyML (`T04, T05, T07`)** | Weeks 13–14 | Collect CSV with `collect_data.py`, export `tinyml_model.h`, test local Web UI |
| **Phase 5: Event Dashboard (`N06`), Testing & Report** | Weeks 14–16 | Run `dashboard/app.py`, verify event detection & CSV export, benchmark latency/accuracy/OTA time, record 5–10 min demo video, finalize PDF report |
