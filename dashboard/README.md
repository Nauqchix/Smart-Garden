# Custom Event Detection & Recording Dashboard (`N06` Bonus +1.0 pt)

Custom-designed FastAPI + SQLite web dashboard that continuously polls live Smart Garden telemetry (either directly from the ESP32-S3 local Web Server or from CoreIOT REST API), **detects environmental/system events**, **persists event history** into SQLite (`events.db`), and exports event logs to CSV.

## Detected & Recorded Events
- `FLOOD_ALERT` (`CRITICAL`): `rain_pct >= 70`
- `HEAT_STRESS_ALERT` (`MAJOR`): `temp_c >= 38.0`
- `SOIL_DRY_ALERT` (`MINOR`): `soil_pct <= 20`
- `AI_STATE_CHANGED` (`INFO`): TinyML classification changes (e.g., `NORMAL` → `NEED_WATER`)
- `PUMP_STATE_CHANGED` (`INFO`): Relay turns `ON` or `OFF`
- `FIELD_NODE_OFFLINE` (`WARNING`): ESP32-C3 Field Node stops reporting (`c3_online == false`)

## Setup & Usage
```powershell
cd "D:\School Project\IOT\Assignment\dashboard"
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
copy .env.example .env
# Edit .env: set DATA_SOURCE=esp32 (and ESP32_HUB_URL) or DATA_SOURCE=coreiot
uvicorn app:app --reload --port 8000
```
Then open `http://localhost:8000` in your browser.
