# Smart Garden IoT System (ESP32-S3 DevKit + ESP32-C3 SuperMini + CoreIOT)

Course Project for **Internet of Things (IoT)** — Semester 261 (2026–2027), Faculty of Computer Science and Engineering, Ho Chi Minh City University of Technology (HCMUT).

A multi-device **Smart Garden IoT System** integrating microclimate monitoring, on-device TinyML inference, bidirectional ESP-NOW communication, a local Web Server, CoreIOT cloud automation with OTA updates, and a custom event-recording web dashboard:
- **Field Node (`ESP32-C3 SuperMini` — `node_field_c3`)**: Reads soil moisture, light intensity, and rain/water level sensors, and actuates the **Relay** (water pump/lamp) with a local heavy-rain fail-safe.
- **Central Hub (`ESP32-S3 DevKit` — `hub_esp32s3`)**: Reads **DHT22** temperature/humidity, displays status on an **I2C 16x2 LCD**, runs **TinyML** inference, hosts an **on-device Web Server**, syncs telemetry/RPC with **CoreIOT**, and supports **OTA Firmware Updates**.
- **Custom Event Dashboard (`dashboard/`)**: FastAPI + SQLite web dashboard that detects threshold/state-change events and records them into persistent storage with CSV export (`N06`).

---

## Documentation

- Technical Specification & Roadmap: [docs/SPEC.md](docs/SPEC.md)
- Hardware Wiring & Bring-up Guide: [docs/WIRING.md](docs/WIRING.md)
- CoreIOT Setup (Dashboard, RuleChain, OTA): [coreiot/README.md](coreiot/README.md)
- TinyML Data Collection & Training Pipeline: [tinyml/README.md](tinyml/README.md)
- Custom Event Detection Dashboard (`N06`): [dashboard/README.md](dashboard/README.md)
- Report Checklist & Self-Assessment Templates: [report/README.md](report/README.md)

---

## Target Scoring Plan (Course Rubric)

| Code | Technology / Feature Element | Max Points |
|---|---|---:|
| `T04 + T05` | On-device TinyML inference on ESP32-S3 + Data collection, training & export tooling | 2.0 |
| `T06` | Bidirectional wireless communication using ESP-NOW (C3 Mini ↔ S3) | 1.5 |
| `T07` | Self-implemented on-device Web Server on ESP32-S3 | 1.0 |
| `T11` | CoreIOT Templates & Dashboard (remote monitoring and control) | 1.0 |
| `T12` | CoreIOT RuleChain for smart irrigation automation | 1.0 |
| `T13` | Threshold alert notifications (CoreIOT Alarms / Telegram / Email) | 0.5 |
| `T14` | OTA firmware updates for ESP32-S3 via CoreIOT | 2.0 |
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
│   ├── SPEC.md                 # Full system specification & 5-phase implementation plan
│   └── WIRING.md               # Pinout tables, ASCII diagrams & electrical safety notes
├── firmware/
│   ├── common/
│   │   └── protocol.h          # Shared ESP-NOW packet structs (C3 <-> S3)
│   ├── node_field_c3/          # PlatformIO project for ESP32-C3 SuperMini
│   └── hub_esp32s3/            # PlatformIO project for ESP32-S3 DevKit (with OTA)
├── tinyml/
│   ├── collect_data.py         # Serial CSV dataset collector
│   ├── train_export.py         # Model trainer & C++ header exporter for ESP32-S3
│   └── data/                   # Recorded CSV datasets (ignored except .gitkeep)
├── coreiot/
│   ├── README.md               # Telemetry schema, RPC spec, RuleChain & OTA guide
│   ├── dashboards/             # Exported CoreIOT dashboard JSON files
│   └── rulechains/             # Exported CoreIOT RuleChain JSON files
├── dashboard/
│   ├── app.py                  # FastAPI + SQLite event detector & recorder (N06)
│   ├── static/index.html       # Custom live & event history dashboard UI
│   └── .env.example            # Data source configuration template
└── report/
    ├── README.md               # 6 required report sections & grading tables
    └── evidence/               # Screenshots & logs for the final report
```

---

## Quick Start

### 1. Initialize the Git Repository
Run these commands in PowerShell inside `D:\School Project\IOT\Assignment`:
```powershell
cd "D:\School Project\IOT\Assignment"
git init
git add .
git commit -m "chore: initialize Smart Garden IoT project skeleton"
```

### 2. Configure Secrets & Flash Firmware
1. Follow the pinout and safety checks in [docs/WIRING.md](docs/WIRING.md).
2. Copy `firmware/hub_esp32s3/include/secrets.example.h` to `firmware/hub_esp32s3/include/secrets.h` (Git-ignored) and fill in your Wi-Fi and CoreIOT device token.
3. Build and flash `firmware/hub_esp32s3` first with PlatformIO, then open the Serial Monitor to read the ESP32-S3 **STA MAC Address** and **Wi-Fi Channel**.
4. Update `HUB_MAC` and `WIFI_CHANNEL` in `firmware/node_field_c3/include/config.h`, then build and flash `firmware/node_field_c3`.
