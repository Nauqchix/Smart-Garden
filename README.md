# Smart Garden IoT System (ESP32-S3 + Tasmota Field Node + CoreIOT)

Course Project for **Internet of Things (IoT)** — Semester 261 (2026–2027), Faculty of Computer Science and Engineering, Ho Chi Minh City University of Technology (HCMUT).

A multi-device **Smart Garden IoT System** integrating soil/microclimate monitoring, multi-mode irrigation (`MANUAL`, `AUTO`, `SCHEDULE`, `AI` TinyML), a Tasmota field node bridged via the CoreIOT Gateway API, an on-device Web Server, CoreIOT Dashboards & HTTPS/SHA-256 OTA updates, and a custom SQLite event-recording web dashboard:
- **Hub (`ESP32-S3 DevKitC-1` — `sg-hub`, `firmware/hub_esp32s3/`)**: Reads soil moisture, DHT11/DHT22 temperature & humidity, and BH1750 illuminance; drives the pump relay, 16x2 I2C LCD, 2-digit 7-segment display, traffic light indicators, and local Web Server; connects directly to **CoreIOT** via MQTT/HTTPS and acts as the gateway for Node 1.
- **Field Node (`ESP32-C3` with **Tasmota** — `sg-field-node`)**: Reads DHT11, INA219 voltage/current/power over I2C (`T01`), and controls an auxiliary relay via HTTP (`Status 10/11`, `Power1 On/Off`).
- **TinyML Pipeline (`tinyml/`)**: Collects labeled telemetry from `sg-hub` or CoreIOT, trains a classifier, and exports `ai_should_water(...)` into `firmware/hub_esp32s3/include/ai_model.h` (`T04 + T05`).
- **Custom Event Dashboard (`dashboard/`)**: FastAPI + SQLite web app detecting threshold/state transitions across both nodes with live charts and CSV export (`N06`).

---

## Documentation

- CoreIOT Telemetry, RPC & Attributes Contract: [coreiot/DEVICE_CONTRACT.md](coreiot/DEVICE_CONTRACT.md)
- Technical Specification & Roadmap: [docs/SPEC.md](docs/SPEC.md)
- Hardware Wiring & Bring-up Guide: [docs/WIRING.md](docs/WIRING.md)
- ESP32-S3 Hub Firmware Guide: [firmware/hub_esp32s3/README.md](firmware/hub_esp32s3/README.md)
- CoreIOT Setup (Dashboard, RuleChain, OTA): [coreiot/README.md](coreiot/README.md)
- TinyML Data Collection & Training Pipeline: [tinyml/README.md](tinyml/README.md)
- Custom Event Detection Dashboard (`N06`): [dashboard/README.md](dashboard/README.md)
- Report Checklist & Self-Assessment Templates: [report/README.md](report/README.md)

---

## Target Scoring Plan (Course Rubric)

| Code | Technology / Feature Element | Max Points |
|---|---|---:|
| `T01` | Sensor using the I2C interface on Tasmota (`sg-field-node` INA219) | 0.5 |
| `T04 + T05` | On-device TinyML inference (`ai_model.h`) + Data collection, training & export tooling | 2.0 |
| `T07` | Self-implemented on-device Web Server on ESP32-S3 | 1.0 |
| `T11` | CoreIOT Templates & Dashboard (`coreiot/dashboards/smart_garden.json`) | 1.0 |
| `T12` | CoreIOT RuleChain for smart automation | 1.0 |
| `T13` | Threshold alert notifications (Dry Soil, Heat Stress, DHT Error, Node Offline, Over-Current) | 0.5 |
| `T14` | OTA firmware updates for ESP32-S3 via CoreIOT (HTTPS + SHA-256) | 2.0 |
| **Total Technology** | *(Component sum = 8.0, rubric cap = 8.0)* | **8.0** |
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
│   └── WIRING.md               # ESP32-S3 DevKitC-1 & Tasmota wiring guide
├── firmware/
│   └── hub_esp32s3/            # PlatformIO firmware for sg-hub (ESP32-S3 DevKitC-1)
├── coreiot/
│   ├── DEVICE_CONTRACT.md      # Authoritative MQTT, RPC, Attribute & Gateway schema
│   ├── README.md               # Dashboard, RuleChain, Alarm & OTA deployment guide
│   ├── dashboards/
│   │   └── smart_garden.json   # Exported 6-state CoreIOT dashboard
│   └── rulechains/             # Exported CoreIOT RuleChain JSON files
├── tinyml/
│   ├── collect_data.py         # Real-sensor & CoreIOT CSV collector (T05)
│   ├── train_export.py         # Classifier trainer & C++ exporter to ai_model.h
│   ├── tests/                  # Unit tests for collector & exporter
│   └── data/                   # Recorded CSV datasets (ignored except .gitkeep)
├── dashboard/
│   ├── app.py                  # FastAPI backend (esp32 / coreiot / demo sources)
│   ├── event_engine.py         # Stateful hysteresis alarm detector & SQLite store (N06)
│   ├── static/index.html       # 3-view web app UI (Overview, Event Log, Nodes & Power)
│   └── tests/                  # Unit tests for event detection & SQLite store
└── report/
    ├── README.md               # 6 required report sections & grading tables
    └── evidence/               # Screenshots & logs for the final report
```

---

## Quick Start

1. **Flash the ESP32-S3 Hub (`sg-hub`)**:
   - Wire your hardware following [docs/WIRING.md](docs/WIRING.md) and connect your USB cable to the **UART USB port** on the ESP32-S3 DevKitC-1 (`ARDUINO_USB_CDC_ON_BOOT=0`).
   - Copy `firmware/hub_esp32s3/include/secrets.example.h` to `firmware/hub_esp32s3/include/secrets.h` (Git-ignored) and fill in your Wi-Fi credentials, CoreIOT `sg-hub` device token, and optional `TASMOTA_HOST`.
   - Build & upload via PlatformIO: `pio run -e esp32s3 -t upload`.
2. **Run the Custom Event Dashboard (`N06`)**:
   - Follow [dashboard/README.md](dashboard/README.md) (`uvicorn app:app --reload --port 8000`) and open `http://localhost:8000`.
3. **Collect Data & Export TinyML (`T04 + T05`)**:
   - Follow [tinyml/README.md](tinyml/README.md) to record labeled CSV samples from `http://<hub-ip>/api/status` and export `firmware/hub_esp32s3/include/ai_model.h`.
