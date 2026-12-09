# Custom Event Detection & Recording Dashboard (`N06` Bonus +1.0 pt)

Custom FastAPI + SQLite web dashboard aligned with [`coreiot/DEVICE_CONTRACT.md`](../coreiot/DEVICE_CONTRACT.md) for **`sg-hub`** (ESP32-S3 DevKitC-1) and **`sg-field-node`** (ESP32-C3 SuperMini over ESP-NOW).

## Features
- **3 Data Sources (`DATA_SOURCE`)**:
  - `esp32`: Polls the ESP32-S3 local Web Server (`/api/status`) over LAN.
  - `coreiot`: Polls `sg-hub` and `sg-field-node` telemetry + shared attributes via CoreIOT REST API and sends RPC commands (`setPump`, `setMode`).
  - `demo`: Built-in cyclic simulator to test UI, alarms, charts, and event logging without hardware.
- **Stateful Event Detection & Hysteresis** (`event_engine.py`):
  - `DRY_SOIL` (`CRITICAL`, `sg-hub`): raises when `soil_pct < min_soil`, clears when `soil_pct >= min_soil + 3` (the 3-point band stops soil-sensor noise around `min_soil` from flooding the log; the CoreIOT device-profile alarm still clears at `min_soil`).
  - `FLOOD_RISK` (`CRITICAL`, `sg-field-node`): raises at `rain_pct >= 70%`, clears at `< 50%`.
  - `HEAT_STRESS` (`MAJOR`, `sg-hub`): raises at `temperature > 38.0 °C`, clears at `< 35.0 °C`.
  - `DHT_ERROR` (`MAJOR`, `sg-hub`): raises when `dht_ok == false`, clears when `dht_ok == true`.
  - `NODE1_OFFLINE` (`WARNING`, `sg-hub`): raises when `node1_online == false`, clears when `node1_online == true`.
  - `HUB_OFFLINE` (`CRITICAL`, `sg-hub`): raises when the hub has been unreachable for `HUB_OFFLINE_AFTER_SEC` (default 15 s) — LAN polling fails, or in `coreiot` mode the newest hub telemetry is older than `HUB_STALE_SEC` (default 30 s). Clears on the next successful poll.
  - Transition events (`INFO`): `IRRIGATION_START`, `IRRIGATION_STOP` (with duration), `MODE_CHANGED`, `GARDEN_STATE_CHANGED`, and `NODE1_RELAY_CHANGED`. A `NEED_WATER -> NORMAL` change is only logged once `soil_pct >= min_soil + 3` (same band as `DRY_SOIL`), so soil-sensor noise does not toggle the garden state in the log.
- **Persistence & Export**: Saves all events and the latest 500 telemetry samples in `events.db` (SQLite) with Chart.js trend charts, severity/device filters, and CSV export (`/api/events/export`).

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
```powershell
python -m unittest discover -s tests -v
```
