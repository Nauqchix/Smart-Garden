# Custom Event Detection & Recording Dashboard (`N06` Bonus +1.0 pt)

Custom FastAPI + SQLite web dashboard aligned with [`coreiot/DEVICE_CONTRACT.md`](../coreiot/DEVICE_CONTRACT.md) for both **`sg-hub`** (ESP32-S3 DevKitC-1) and **`sg-field-node`** (ESP32-C3 Tasmota).

## Features
- **3 Data Sources (`DATA_SOURCE`)**:
  - `esp32`: Polls the ESP32-S3 local Web Server (`/api/status`) and optionally Node 1 Tasmota (`Status 10` / `Status 11`) over LAN.
  - `coreiot`: Polls `sg-hub` and `sg-field-node` telemetry + shared attributes via CoreIOT REST API and sends RPC commands (`setPump`, `setMode`, `setRelay`).
  - `demo`: Built-in cyclic simulator to test UI, alarms, charts, and event logging without hardware.
- **Stateful Event Detection & Hysteresis** (`event_engine.py`):
  - `DRY_SOIL` (`CRITICAL`): raises when `soil_pct < min_soil`, clears when `soil_pct >= min_soil`.
  - `HEAT_STRESS` (`MAJOR`, both `sg-hub` & `sg-field-node`): raises at `temperature > 38.0 °C`, clears at `< 35.0 °C`.
  - `DHT_ERROR` (`MAJOR`): raises when `dht_ok == false`, clears when `dht_ok == true`.
  - `NODE1_OFFLINE` (`WARNING`): raises when `node1_online == false`, clears when `node1_online == true`.
  - `OVER_CURRENT` (`MAJOR`, `sg-field-node`): raises at `current > 1.0 A`, clears at `< 0.8 A`.
  - Transition events (`INFO`): `IRRIGATION_START`, `IRRIGATION_STOP` (with duration), `MODE_CHANGED`, `GARDEN_STATE_CHANGED`, and `NODE1_RELAY_CHANGED`.
- **Persistence & Export**: Saves all events and the latest 500 telemetry samples in `events.db` (SQLite) with live SVG trend charts, severity/device filters, and one-click CSV download (`/api/events/export`).

## Setup & Run
```powershell
cd "D:\School Project\IOT\Assignment\dashboard"
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
copy .env.example .env
# Set DATA_SOURCE=demo (or esp32 / coreiot) in .env
uvicorn app:app --reload --port 8000
```
Open `http://localhost:8000` in your browser.

## Unit Tests
Run the event detector & SQLite store test suite (uses Python stdlib `unittest`):
```powershell
python -m unittest discover -s tests -v
```
