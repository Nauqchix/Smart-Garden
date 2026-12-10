# Smart Garden IoT System (ESP32-S3 + ESP32-C3 SuperMini + CoreIOT)

Course Project for **Internet of Things (IoT)** — Semester 261 (2026–2027), Faculty of Computer Science and Engineering, Ho Chi Minh City University of Technology (HCMUT).

A multi-device **Smart Garden IoT System** integrating microclimate & soil sensing, bidirectional **ESP-NOW** communication, multi-mode irrigation (`MANUAL`, `AUTO`, `SCHEDULE`, `AI` TinyML) with rain-safety interlocks, an on-device Web Server, CoreIOT Dashboards & HTTPS/SHA-256 OTA updates, and a custom SQLite event-recording web dashboard:
- **Field Node (`ESP32-C3 SuperMini` — `sg-field-node`, `firmware/node_field_c3/`)**: Reads Soil Moisture (`GPIO0`) and Rain/Water Level (`GPIO3`) sensors, drives the 5V Pump Relay (`GPIO4`) with a local heavy-rain fail-safe, and exchanges packets with the hub over **ESP-NOW (`T06`)**.
- **Central Hub (`ESP32-S3 DevKit` — `sg-hub`, `firmware/hub_esp32s3/`)**: Reads **DHT22** (`GPIO6`) and **BH1750** illuminance (`I2C 0x23`), displays live metrics on an **I2C 16x2 LCD** (`GPIO8/9`) and onboard RGB NeoPixel (`GPIO48`), runs **TinyML (`T04`)** inference (`ai_should_water`), hosts an **on-device Web Server (`T07`)**, syncs with **CoreIOT** via MQTT/Gateway API/HTTPS OTA (`T11–T14`).
- **TinyML Pipeline (`tinyml/`)**: Collects labeled samples from `sg-hub` or CoreIOT, trains a classifier, and exports `ai_should_water(...)` into `firmware/hub_esp32s3/include/ai_model.h` (`T05`).
- **Custom Event Dashboard (`dashboard/`)**: FastAPI + SQLite web app detecting threshold/state transitions across both nodes with live Chart.js plots and CSV export (`N06`).

---

## Documentation

- CoreIOT Telemetry, RPC & Attributes Contract: [coreiot/DEVICE_CONTRACT.md](coreiot/DEVICE_CONTRACT.md)
- Technical Specification & Roadmap: [docs/SPEC.md](docs/SPEC.md)
- Hardware Wiring & Bring-up Guide: [docs/WIRING.md](docs/WIRING.md)
- Hardware Test Procedures: [docs/TESTING.md](docs/TESTING.md)
- ESP32-S3 Hub Firmware Guide: [firmware/hub_esp32s3/README.md](firmware/hub_esp32s3/README.md)
- CoreIOT Setup (Dashboard, RuleChain, OTA): [coreiot/README.md](coreiot/README.md)
- TinyML Data Collection & Training Pipeline: [tinyml/README.md](tinyml/README.md)
- Custom Event Detection Dashboard (`N06`): [dashboard/README.md](dashboard/README.md)
- Report Checklist & Self-Assessment Templates: [report/README.md](report/README.md)

---

## Target Scoring Plan (Course Rubric)

| Code | Technology / Feature Element | Max Points |
|---|---|---:|
| `T04 + T05` | On-device TinyML inference (`ai_model.h`) + Data collection, training & export tooling | 2.0 |
| `T06` | Bidirectional wireless communication using ESP-NOW (ESP32-C3 SuperMini ↔ ESP32-S3) | 1.5 |
| `T07` | Self-implemented on-device Web Server on ESP32-S3 | 1.0 |
| `T11` | CoreIOT Templates & Dashboard (`coreiot/dashboards/smart_garden.json`) | 1.0 |
| `T12` | CoreIOT RuleChain for smart automation | 1.0 |
| `T13` | Threshold alert notifications (`Dry Soil`, `Flood Risk`, `Heat Stress`, `DHT Error`, `Node Offline`) | 0.5 |
| `T14` | OTA firmware updates for ESP32-S3 via CoreIOT (HTTPS + SHA-256) | 2.0 |
| **Total Technology** | *(Component sum = 9.0, rubric cap = 8.0)* | **8.0** |
| `N06` | *(Bonus)* Custom-designed dashboard able to detect and record events (rubric cap = 1.0) | **1.0** |
| Report | PDF report (`[ClassCode]_[GroupCode]_IoTReport.pdf`), GitHub repo & 5–10 min demo video | **2.0** |
| **Target Total** | | **10.0** |

---

## Repository Structure

```text
Assignment/
├── .gitignore
├── README.md
├── docs/
│   ├── SPEC.md                 # Full system specification & implementation plan
│   └── WIRING.md               # Pinout tables & wiring diagrams for S3 + C3 Mini
├── firmware/
│   ├── common/
│   │   └── protocol.h          # Shared packed ESP-NOW packet structs (C3 <-> S3)
│   ├── node_field_c3/          # PlatformIO firmware for sg-field-node (ESP32-C3 SuperMini)
│   └── hub_esp32s3/            # PlatformIO firmware for sg-hub (ESP32-S3 DevKit)
├── coreiot/
│   ├── DEVICE_CONTRACT.md      # Authoritative MQTT, RPC, Attribute & Gateway schema
│   ├── README.md               # Dashboard, RuleChain, Alarm & OTA deployment guide
│   ├── dashboards/
│   │   └── smart_garden.json   # Exported CoreIOT dashboard
│   └── rulechains/             # Exported CoreIOT RuleChain JSON files
├── tinyml/
│   ├── collect_data.py         # Real-sensor & CoreIOT CSV collector (T05)
│   ├── train_export.py         # Classifier trainer & C++ exporter to ai_model.h
│   ├── tests/                  # Unit tests for collector & exporter
│   └── data/                   # Recorded CSV datasets (ignored except .gitkeep)
├── dashboard/
│   ├── app.py                  # FastAPI backend (esp32 / coreiot / demo sources)
│   ├── event_engine.py         # Stateful hysteresis alarm detector & SQLite store (N06)
│   ├── static/index.html       # 3-view web app UI (Overview, Event Log, Nodes)
│   └── tests/                  # Unit tests for event detection & SQLite store
└── report/
    ├── README.md               # 6 required report sections & grading tables
    └── evidence/               # Screenshots & logs for the final report
```

---

## Quick Start

1. **Wire & Flash ESP32-S3 Hub (`sg-hub`) First**:
   - Follow [docs/WIRING.md](docs/WIRING.md).
   - Copy `firmware/hub_esp32s3/include/secrets.example.h` to `firmware/hub_esp32s3/include/secrets.h` (Git-ignored) and fill in your 2.4 GHz Wi-Fi and CoreIOT `sg-hub` token.
   - Build & upload `firmware/hub_esp32s3` (`pio run -e esp32s3 -t upload`) and open Serial Monitor (`115200`) to record the hub's **STA MAC**.
2. **Configure & Flash ESP32-C3 Field Node (`sg-field-node`)**:
   - Update `HUB_MAC` in `firmware/node_field_c3/include/config.h`. The Wi-Fi channel is detected automatically (the C3 scans channels 1–13 until the hub answers and remembers it).
   - Build & upload `firmware/node_field_c3` (`pio run -e esp32c3 -t upload`).
3. **Run the Custom Event Dashboard (`N06`) & TinyML (`T04 + T05`)**:
   - Start `dashboard/` (`uvicorn app:app --reload --port 8000`) and open `http://localhost:8000`.
   - Record real samples with `tinyml/collect_data.py` and export `ai_model.h` via `tinyml/train_export.py`.
