# Technical Specification — Smart Garden IoT System

## 1. System Overview & Architecture

The Smart Garden IoT System combines **microclimate/soil monitoring, multi-mode automated irrigation, on-device TinyML inference, Tasmota I2C sensing, CoreIOT cloud management with HTTPS OTA updates, and a custom SQLite event-recording web dashboard**.

- **Central Hub (`ESP32-S3 DevKitC-1` — CoreIOT device `sg-hub`)**: Samples capacitive soil moisture (`GPIO14`), DHT11/DHT22 (`GPIO3`), and BH1750 illuminance (`I2C 0x23`); actuates the pump relay (`GPIO4`), 16x2 I2C LCD, 74HC595 2-digit 7-segment display, traffic-light status LEDs, and alert LED; runs the 4-mode irrigation state machine (`MANUAL`, `AUTO`, `SCHEDULE`, `AI`), an on-device HTTP Web Server (`T07`), CoreIOT MQTT + HTTPS OTA (`T14`), and polls Node 1 over HTTP to bridge it via the CoreIOT Gateway API.
- **Field Node (`ESP32-C3` running Tasmota — CoreIOT device `sg-field-node`)**: Reads DHT11 and an I2C **INA219** voltage/current/power sensor (`T01`) and drives an auxiliary relay (`POWER1`), polled over LAN HTTP (`Status 10`, `Status 11`, `Power1 On/Off`) by `sg-hub`.
- **Custom Event Dashboard (`dashboard/`, `N06`)**: FastAPI + SQLite web application polling `sg-hub` (LAN or CoreIOT REST API), evaluating hysteresis alarms and state transitions across both nodes, rendering interactive trends, and exporting event logs to CSV.

```mermaid
flowchart LR
    subgraph Node1["Field Node (ESP32-C3 · Tasmota)"]
        INA["INA219 I2C (T01)"] --> C3["Tasmota Firmware"]
        DHT_N1["DHT11"] --> C3
        C3 --> REL_N1["Aux Relay (POWER1)"]
    end

    C3 <-->|"LAN HTTP (Status 10/11, Power1)"| S3

    subgraph Hub["Central Hub (ESP32-S3 DevKitC-1 · sg-hub)"]
        SOIL["Soil Moisture (GPIO14)"] --> S3["ESP32-S3 Hub"]
        DHT_S3["DHT11/DHT22 (GPIO3)"] --> S3
        LUX["BH1750 I2C (0x23)"] --> S3
        S3 --> PUMP["Pump Relay (GPIO4)"]
        S3 --> DISP["LCD 16x2 + 7-Seg + Traffic Light"]
        S3 --> AI["TinyML ai_should_water() (T04)"]
        S3 --> WEB["Local Web Server (T07)"]
    end

    S3 <-->|"MQTT Telemetry / RPC / Gateway / HTTPS OTA (T11-T14)"| CORE["CoreIOT Platform"]
    CORE --> RC["RuleChain & Alarms (T12, T13)"]
    WEB <-->|"LAN Polling (or CoreIOT REST)"| DASH["Custom Event Dashboard (SQLite + CSV, N06)"]
```

---

## 2. Technology Elements Mapping & Scoring Plan

Course grading formula (per `Project_Annoucement_IoT.pdf`):
`Project score = min(8; Σ Technology) + Report (≤ 2) + min(1; Σ Advanced)` (maximum **10 points**).

| Code | Rubric Element | Points | Implementation in This System | Required Evidence (Report & Video) |
|---|---|---:|---|---|
| **T01** | Sensor using I2C interface on Tasmota | 0.5 | `sg-field-node` (ESP32-C3 Tasmota) reads I2C INA219 voltage/current/power; `sg-hub` bridges readings to CoreIOT | Tasmota console/UI screenshot + CoreIOT `sg-field-node` telemetry chart |
| **T04** | Information inferred by AI (TinyML on device) | 1.0 | `ai_should_water(tempC, humidity, soilPct, lux, minSoil)` in `firmware/hub_esp32s3/include/ai_model.h` executed in `Mode::AI` | Serial `[MODE] AI` / irrigation logs + LCD/Dashboard showing `AI` trigger |
| **T05** | Tooling for data collection, training & export | 1.0 | `tinyml/collect_data.py` records labeled CSV from `/api/status` or CoreIOT + `tinyml/train_export.py` trains & exports `ai_model.h` | CLI screenshots, test/CV accuracy, confusion matrix, dataset summary |
| **T07** | On-device Web Server (self-implemented) | 1.0 | `src/web_local.cpp` serves `GET /`, `GET /api/status`, `POST /api/pump`, `POST /api/mode` on ESP32-S3 port 80 | Browser screenshot + video toggling pump/mode via local IP |
| **T11** | CoreIOT templates, dashboards & remote control | 1.0 | `coreiot/dashboards/smart_garden.json` (6 states) bound to `sg-hub` and `sg-field-node` with RPC switches & settings | CoreIOT Dashboard screenshots + video controlling both devices |
| **T12** | CoreIOT RuleChain smart features | 1.0 | CoreIOT RuleChain processing telemetry & automation/notification flows saved in `coreiot/rulechains/` | RuleChain diagram screenshot + Debug log + exported JSON |
| **T13** | Alert notifications on threshold exceedance | 0.5 | CoreIOT Device Profile alarm rules (`Dry Soil`, `Heat Stress`, `DHT Sensor Error`, `Node 1 Offline`, `Over Current`) | CoreIOT Alarm table screenshot + notification evidence |
| **T14** | OTA firmware updates for devices | 2.0 | `src/ota.cpp` downloads firmware via CoreIOT HTTPS, verifies SHA-256, flashes `min_spiffs.csv` slot, and reports `UPDATED` | CoreIOT `UPDATED` status screenshot + video `v2.0.0 -> v2.0.1` |
| **N06** | *(Bonus)* Custom-designed dashboard able to detect and record events | 1.0 | `dashboard/` (FastAPI + SQLite + 3-view Web UI) detects hysteresis alarms & irrigation transitions, logs to `events.db`, exports CSV | Dashboard UI screenshots, live video, exported `smart_garden_events.csv` |

> **Technology Total:** `8.0 / 8.0` · **Advanced Bonus:** `1.0 / 1.0` (`N06`) · **Report + GitHub + Video:** target `2.0 / 2.0` → **10.0 / 10.0**.

---

## 3. CoreIOT Device & Irrigation Contract (`T01`, `T11`, `T12`, `T13`, `T14`)

The authoritative MQTT, RPC, Shared Attribute, Gateway API, Irrigation Priority, and Alarm definitions live in [`coreiot/DEVICE_CONTRACT.md`](../coreiot/DEVICE_CONTRACT.md):
- **Irrigation Modes (`sg-hub`)**:
  - `MANUAL`: user control via CoreIOT `setPump`, local Web UI, or hardware push button (`GPIO18`).
  - `AUTO` (`PROFILE`): starts at `soil_pct <= min_soil` (default 40), stops at midpoint `(min_soil + max_soil) / 2` (default 60).
  - `SCHEDULE`: daily UTC+7 `HH:MM/seconds` slots (e.g., `06:00/300,17:30/300`).
  - `AI` (`T04`): runs `ai_should_water()` exported from `tinyml/train_export.py` with 90s watering bursts and cooldown.
- **Safety Guarantees**: 15-minute maximum single-run cut-off (`MAX_PUMP_RUN_S = 900`), 60s lockout after manual OFF, and pump forced OFF before OTA flashing begins.

---

## 4. TinyML Specification (`T04`, `T05`)

- **CSV Dataset Columns**: `timestamp_utc, temperature, humidity, soil_pct, lux, min_soil, should_water` (`0` or `1`).
- **Model Features**: `[temperature, humidity, soil_margin, lux]` where `soil_margin = soil_pct - min_soil`, allowing on-device predictions to adapt dynamically whenever `min_soil` changes via CoreIOT Shared Attributes.
- **Supported Architectures**: `DecisionTreeClassifier` (`--model tree`, zero-dependency C++ `if/else`) or compact 1-hidden-layer ReLU MLP (`--model mlp`) with `isfinite()` median-imputation guards.

---

## 5. Custom Event Detection Dashboard (`N06`)

Implemented in `dashboard/` (`event_engine.py`, `app.py`, `static/index.html`):
- **Data Sources (`DATA_SOURCE`)**: `esp32` (direct LAN polling + optional Tasmota), `coreiot` (REST timeseries + Shared Attributes + RPC), or `demo` (built-in cyclic simulator).
- **Stateful Hysteresis Alarms & Events**: `DRY_SOIL`, `HEAT_STRESS` (both nodes, >38°C / <35°C), `DHT_ERROR`, `NODE1_OFFLINE`, `OVER_CURRENT` (>1.0A / <0.8A), `IRRIGATION_START`, `IRRIGATION_STOP` (with duration), `MODE_CHANGED`, `GARDEN_STATE_CHANGED`, and `NODE1_RELAY_CHANGED`.
- **Storage & Export**: SQLite (`events.db`) with severity/device filtering, search, live Chart.js telemetry graphs, and CSV export (`/api/events/export`).
