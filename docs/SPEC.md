# Technical Specification — Smart Garden IoT System

## 1. System Overview & Architecture

The Smart Garden IoT System combines **microclimate/soil/rain monitoring, bidirectional ESP-NOW wireless communication, multi-mode irrigation with rain-safety interlocks, on-device TinyML inference, CoreIOT cloud automation with HTTPS OTA updates, and a custom SQLite event-recording web dashboard**.

- **Field Node (`ESP32-C3 SuperMini` — CoreIOT device `sg-field-node`)**: Samples Soil Moisture (`GPIO0`) and Rain/Water Level (`GPIO3`), actuates the 5V Pump Relay (`GPIO4`) with a local heavy-rain fail-safe (`>= 70%`), and communicates with `sg-hub` via bidirectional **ESP-NOW (`T06`)**.
- **Central Hub (`ESP32-S3 DevKit` — CoreIOT device `sg-hub`)**: Samples **DHT22** (`GPIO6`) and **BH1750** illuminance (`I2C 0x23`), renders live status on an **I2C 16x2 LCD** (`GPIO8/9`) and onboard RGB NeoPixel (`GPIO48`), runs the 4-mode irrigation controller (`MANUAL`, `AUTO`, `SCHEDULE`, `AI` TinyML), serves an on-device HTTP Web Server (`T07`), bridges `sg-field-node` to CoreIOT via the Gateway MQTT API, and supports HTTPS + SHA-256 **OTA (`T14`)**.
- **Custom Event Dashboard (`dashboard/`, `N06`)**: FastAPI + SQLite web application polling `sg-hub` (LAN or CoreIOT REST API), evaluating hysteresis alarms and transitions across both nodes, rendering Chart.js trends, and exporting event logs to CSV.

```mermaid
flowchart LR
    subgraph Node1["Field Node (ESP32-C3 SuperMini · sg-field-node)"]
        SOIL["Soil Moisture (GPIO0)"] --> C3["ESP32-C3 Mini"]
        RAIN["Rain / Water (GPIO3)"] --> C3
        C3 -->|"GPIO4"| RELAY["5V Pump Relay"]
    end

    C3 <-->|"ESP-NOW 2-Way (T06)"| S3

    subgraph Hub["Central Hub (ESP32-S3 DevKit · sg-hub)"]
        DHT["DHT22 (GPIO6)"] --> S3["ESP32-S3 Hub"]
        LUX["BH1750 (I2C 0x23)"] --> S3
        S3 -->|"I2C (SDA=8, SCL=9)"| LCD["LCD 16x2 + NeoPixel (GPIO48)"]
        S3 --> AI["TinyML ai_should_water() (T04)"]
        S3 --> WEB["Local Web Server (T07)"]
    end

    S3 <-->|"MQTT / RPC / Gateway / HTTPS OTA (T11-T14)"| CORE["CoreIOT Platform"]
    CORE --> RC["RuleChain & Alarms (T12, T13)"]
    WEB <-->|"LAN Polling (or CoreIOT REST)"| DASH["Custom Event Dashboard (SQLite + CSV, N06)"]
```

---

## 2. Technology Elements Mapping & Scoring Plan

Course grading formula (per `Project_Annoucement_IoT.pdf`):
`Project score = min(8; Σ Technology) + Report (≤ 2) + min(1; Σ Advanced)` (maximum **10 points**).

| Code | Rubric Element | Points | Implementation in This System | Required Evidence (Report & Video) |
|---|---|---:|---|---|
| **T04** | Information inferred by AI (TinyML on device) | 1.0 | `ai_should_water(tempC, humidity, soilPct, lux, rainPct, minSoil)` in `firmware/hub_esp32s3/include/ai_model.h` executed in `Mode::AI` | Serial `[MODE] AI` / irrigation logs + LCD/Dashboard showing `AI` trigger |
| **T05** | Tooling for data collection, training & export | 1.0 | `tinyml/collect_data.py` records labeled CSV from `/api/status` or CoreIOT + `tinyml/train_export.py` trains & exports `ai_model.h` | Dataset + collection logs + metrics in `report/evidence/tinyml/`, test/CV accuracy, confusion matrix, block setup photos |
| **T06** | Wireless communication using ESP-NOW | 1.5 | `node_field_c3` sends `FieldTelemetryPacket` every 2s to `hub_esp32s3`; `hub_esp32s3` sends `FieldCommandPacket` to actuate the relay on C3 | Serial logs from both boards + wireless actuation video |
| **T07** | On-device Web Server (self-implemented) | 1.0 | `src/web_local.cpp` serves `GET /`, `GET /api/status`, `POST /api/pump`, `POST /api/mode` on ESP32-S3 port 80 | Browser screenshot + video toggling pump/mode via local IP |
| **T11** | CoreIOT templates, dashboards & remote control | 1.0 | `coreiot/dashboards/smart_garden.json` bound to `sg-hub` and `sg-field-node` with RPC switches & settings | CoreIOT Dashboard screenshots + video controlling both devices |
| **T12** | CoreIOT RuleChain smart features | 1.0 | CoreIOT RuleChain processing telemetry & automation/notification flows saved in `coreiot/rulechains/` | RuleChain diagram screenshot + Debug log + exported JSON |
| **T13** | Alert notifications on threshold exceedance | 0.5 | CoreIOT Device Profile alarm rules (`Dry Soil`, `Flood Risk`, `Heat Stress`, `DHT Sensor Error`, `Node 1 Offline`) | CoreIOT Alarm table screenshot + notification evidence |
| **T14** | OTA firmware updates for devices | 2.0 | `src/ota.cpp` downloads firmware via CoreIOT HTTPS, verifies SHA-256, flashes `min_spiffs.csv` slot, and reports `UPDATED` | CoreIOT `UPDATED` status screenshot + video `v2.0.0 -> v2.0.1` |
| **N06** | *(Bonus)* Custom-designed dashboard able to detect and record events | 1.0 | `dashboard/` (FastAPI + SQLite + 3-view Web UI) detects hysteresis alarms & irrigation transitions, logs to `events.db`, exports CSV | Dashboard UI screenshots, live video, exported `smart_garden_events.csv` |

> **Technology Total:** `9.0` → capped at **8.0 / 8.0** · **Advanced Bonus:** `1.0 / 1.0` (`N06`) · **Report + GitHub + Video:** `2.0 / 2.0` → **10.0 / 10.0**.

---

## 3. CoreIOT Device & Irrigation Contract (`T06`, `T11–T14`)

The authoritative MQTT, RPC, Shared Attribute, Gateway API, and Alarm definitions live in [`coreiot/DEVICE_CONTRACT.md`](../coreiot/DEVICE_CONTRACT.md):
- **Irrigation Modes (`sg-hub`)**:
  - `MANUAL`: user control via CoreIOT `setPump`, local Web UI, or Gateway `setRelay`.
  - `AUTO` (`PROFILE`): starts at `soil_pct <= min_soil` (default 40) when `rain_pct < rain_stop` (default 50), stops at midpoint `(min_soil + max_soil) / 2` (default 60) or if rain is detected.
  - `SCHEDULE`: daily UTC+7 `HH:MM/seconds` slots (e.g., `06:00/300,17:30/300`), skipped/stopped when `rain_pct >= rain_stop`.
  - `AI` (`T04`): runs `ai_should_water()` exported from `tinyml/train_export.py` with 90s bursts and 10-minute cooldown.
- **Safety Guarantees**: 15-minute maximum single-run cut-off (`MAX_PUMP_RUN_S = 900`), local heavy-rain fail-safe on ESP32-C3 (`RAIN_FAILSAFE_PCT = 70`), and pump forced OFF before OTA flashing begins.

---

## 4. TinyML Specification (`T04`, `T05`)

- **Scenario**: indoor bed / greenhouse under a grow lamp — water when the soil is dry, wait while the lamp is on unless the soil is very dry, never water when the water-level sensor reads high. Full procedure and results: [`tinyml/README.md`](../tinyml/README.md).
- **CSV Dataset Columns**: `timestamp_utc, temperature, humidity, soil_pct, lux, rain_pct, min_soil, should_water` (`0` or `1`).
- **Candidate Features**: `[temperature, humidity, soil_margin, lux, rain_pct]` where `soil_margin = soil_pct - min_soil`; `--features` selects the subset a model uses.
- **Supported Architectures**: `DecisionTreeClassifier` (`--model tree`) or compact 1-hidden-layer ReLU MLP (`--model mlp`) with `isfinite()` median-imputation guards; MLP inputs are clamped to the training range.
- **Deployed Model**: MLP `3 → 8 → 1` on `soil_margin, lux, rain_pct`, trained on 270 labelled samples (82 unique) recorded on the real hardware; test / CV / unique-row CV accuracy 1.000. Waters below 43 % soil with the lamp off, below 19 % with the lamp on (≥ ~310 lx), never at water level ≥ 18 %.

---

## 5. Custom Event Detection Dashboard (`N06`)

Implemented in `dashboard/` (`event_engine.py`, `app.py`, `static/index.html`):
- **Data Sources (`DATA_SOURCE`)**: `esp32` (direct LAN polling), `coreiot` (REST timeseries + Shared Attributes + RPC), or `demo` (built-in cyclic simulator).
- **Stateful Hysteresis Alarms & Events**: `DRY_SOIL`, `FLOOD_RISK` (`>= 70%` / `< 50%`), `HEAT_STRESS` (`> 38°C` / `< 35°C`), `DHT_ERROR`, `NODE1_OFFLINE`, `IRRIGATION_START`, `IRRIGATION_STOP` (with duration), `MODE_CHANGED`, `GARDEN_STATE_CHANGED`, and `NODE1_RELAY_CHANGED`.
- **Storage & Export**: SQLite (`events.db`) with severity/device filtering, Chart.js trend graphs, and CSV export (`/api/events/export`).
