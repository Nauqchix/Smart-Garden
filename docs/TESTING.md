# Hardware Test Procedures

Step-by-step test scenarios run on the real hardware. Each scenario lists the expected result and the evidence to capture for **Section 4 (Measurement and Testing)** of the report and the demo video.

| ID | Scenario | Element |
|---|---|---|
| [TC-N06-01](#tc-n06-01--hub-offline-alarm-lan-mode) | Hub offline alarm (LAN mode) | `N06` |
| [TC-N06-02](#tc-n06-02--dry-soil-alarm-ignores-sensor-jitter) | Dry soil alarm ignores sensor jitter | `N06` |
| [TC-T04-01](#tc-t04-01--ai-irrigation-decisions-on-the-hub) | AI irrigation decisions on the hub | `T04` |

---

## TC-N06-01 — Hub Offline Alarm (LAN mode)

Verifies that the custom event dashboard detects when the ESP32-S3 hub (`sg-hub`) stops responding, records a `HUB_OFFLINE` alarm, and clears it when the hub comes back.

### Prerequisites
- `sg-hub` (ESP32-S3) flashed, connected to Wi-Fi, and showing its IP on **LCD page 3**.
- The PC running the dashboard is on the **same Wi-Fi network** as the hub.
- Dashboard environment set up (`dashboard/.venv`, see [dashboard/README.md](../dashboard/README.md)).
- Delete `dashboard/events.db` first so the event log only contains this test run.

### Setup
Edit `dashboard/.env`:

```ini
DATA_SOURCE=esp32
ESP32_HUB_URL=http://<hub IP from LCD page 3>
HUB_OFFLINE_AFTER_SEC=15
```

> [!NOTE]
> Restart uvicorn after every `.env` change — `--reload` only watches the Python files.

### Steps

| # | Action | Expected result |
|---|---|---|
| 1 | Start the dashboard: `cd dashboard`, `.\.venv\Scripts\Activate.ps1`, `uvicorn app:app --port 8000`, then open `http://localhost:8000` | Live data appears; header shows `ESP32 · <time> UTC` with no error |
| 2 | **Unplug the ESP32-S3's USB cable** and note the time | Header turns red with a connection error |
| 3 | Wait about **15–20 s** | `HUB_OFFLINE` (`CRITICAL`) appears in active alarms and in the **Event Log** view: `ESP32-S3 Hub (sg-hub) unreachable for 15s: connection failed`. No duplicate events while the hub stays down |
| 4 | **Plug the USB cable back in** and note the time | Hub reboots and rejoins Wi-Fi (about 5–10 s) |
| 5 | Wait for the next poll | `HUB_OFFLINE_CLEARED` (`INFO`) is logged; the alarm disappears from active alarms and live data resumes |

### Evidence to capture
- Screenshot of the **Event Log** view showing the `HUB_OFFLINE` / `HUB_OFFLINE_CLEARED` pair.
- Screenshot of the Overview with the `HUB_OFFLINE` alarm active.
- Exported CSV (**Export CSV** button → `smart_garden_events.csv`).
- Video clip: unplug the hub → alarm appears → plug back in → alarm clears.

Save files to `report/evidence/`.

### Results

| Run | Unplugged at | Alarm raised at | Detection time (s) | Plugged in at | Cleared at | Recovery time (s) | Pass / Fail |
|---|---|---|---:|---|---|---:|---|
| 1 | | | | | | | |
| 2 | | | | | | | |
| 3 | | | | | | | |

---

## TC-N06-02 — Dry Soil Alarm Ignores Sensor Jitter

Verifies that the dashboard raises `DRY_SOIL` once when soil moisture drops below `min_soil`, does **not** raise/clear repeatedly while the reading jitters around the threshold, and clears only when moisture reaches `min_soil + 3`. The `NORMAL` ↔ `NEED_WATER` garden-state events follow the same thresholds.

| | Default (`min_soil = 40`) |
|---|---|
| Raise | `soil_pct < 40` |
| Clear | `soil_pct >= 43` |
| Between 40 and 42 | No change — the alarm keeps its current state |

### Prerequisites
- Both boards running: `sg-hub` (ESP32-S3) and `sg-field-node` (ESP32-C3) with the soil probe on `GPIO0`; LCD page 2 shows `C3OK`.
- The PC running the dashboard is on the **same Wi-Fi network** as the hub.
- A cup of water or moist soil for the probe.
- Delete `dashboard/events.db` first so the event log only contains this test run.

### Setup
Edit `dashboard/.env`:

```ini
DATA_SOURCE=esp32
ESP32_HUB_URL=http://<hub IP from LCD page 3>
```

> [!IMPORTANT]
> Switch the hub to **`MANUAL`** mode before starting (dashboard mode buttons or `http://<hub-ip>/`). In `AUTO` mode the hub starts the pump as soon as `soil_pct <= min_soil`, which turns this into an irrigation test.

### Steps

Watch the soil reading on the dashboard Overview (or LCD page 1, `S<value>%`).

| # | Action | Expected result |
|---|---|---|
| 1 | Start the dashboard and open `http://localhost:8000`. Note the `min_soil` value (default `40`) | Live data appears, no `DRY_SOIL` alarm |
| 2 | Put the probe in water or moist soil until the reading is **≥ 45%** | No `DRY_SOIL` alarm |
| 3 | **Slowly lift the probe out** until the reading drops **below 40%** | Exactly one `DRY_SOIL` (`CRITICAL`, `RAISED`): `Soil moisture dropped to 39% (threshold < 40%)`, and one `GARDEN_STATE_CHANGED`: `NORMAL -> NEED_WATER` |
| 4 | Hold the probe so the reading **hovers between 38% and 42%** for about **1 minute** (~12 polls) | No new `DRY_SOIL`, `DRY_SOIL_CLEARED` or `GARDEN_STATE_CHANGED` events; the alarm stays active |
| 5 | **Push the probe back in** until the reading is **≥ 43%** | Exactly one `DRY_SOIL_CLEARED` (`INFO`): `Soil moisture recovered to 43% (>= 43%)`, and one `GARDEN_STATE_CHANGED`: `NEED_WATER -> NORMAL` |

**Pass:** the Event Log shows exactly **one** `DRY_SOIL` → `DRY_SOIL_CLEARED` pair and **one** `NORMAL -> NEED_WATER` → `NEED_WATER -> NORMAL` pair.

> [!NOTE]
> - The **live** garden state (Overview card, LCD page 2, NeoPixel colour) comes straight from the hub firmware, which switches exactly at `min_soil`, so it may still toggle during step 4. Only the logged events are held — this does not fail the test.
> - CoreIOT's own *Dry Soil* device-profile alarm clears at `min_soil`, so it clears slightly earlier than the dashboard's alarm. This is expected.

### Evidence to capture
- Screenshot of the **Event Log** showing the single `DRY_SOIL` / `DRY_SOIL_CLEARED` pair.
- Screenshot of the Overview soil chart covering the hover period (reading crossing 40% several times).
- Exported CSV (**Export CSV** button → `smart_garden_events.csv`).
- Video clip: lift probe → alarm raised → reading hovers with no new events → probe back in → alarm clears.

Save files to `report/evidence/`.

### Results

| Run | `min_soil` | Raised at (soil %) | Hover range (%) | Hover duration (s) | Extra `DRY_SOIL*` events during hover | Extra `GARDEN_STATE_CHANGED` during hover | Cleared at (soil %) | Pass / Fail |
|---|---:|---:|---|---:|---:|---:|---:|---|
| 1 | | | | | | | | |
| 2 | | | | | | | | |
| 3 | | | | | | | | |

---

## TC-T04-01 — AI Irrigation Decisions on the Hub

Verifies that the trained model in `ai_model.h` (see [tinyml/README.md](../tinyml/README.md)) makes the expected watering decisions on the real ESP32-S3 in `AI` mode: wait while the grow lamp is on and the soil is near the threshold, water when the lamp goes off, water very dry soil even under the lamp, and never water when the water level is high.

### Prerequisites
- `sg-hub` flashed with the trained `ai_model.h`; `sg-field-node` (C3) online (LCD page 2 shows `C3OK`).
- Hub serial monitor open (`115200`) to see `[IRR]` lines, and `http://<hub-ip>/` open to read soil / lux / rain.
- The lab setup used for the dataset: paper towel + water drops for the soil probe, phone flashlight propped at a fixed distance from the BH1750 as the "grow lamp" (~670 lx; room light ~140 lx).

> [!IMPORTANT]
> After every AI watering run the hub waits **10 minutes** before the AI decides again (`AI_COOLDOWN_S`). Changing mode does **not** clear this wait — **restart the hub** (RST button or re-plug USB) between steps that expect a start. The mode is saved, so the hub comes back in `AI`.

> [!NOTE]
> The relay switches for real. Disconnect the pump or point its outlet into a container.

### Steps

| # | Setup (check on `http://<hub-ip>/`) | Action | Expected result |
|---|---|---|---|
| 1 | Damp towel, soil **36–38 %**, lamp **on** (≥ 500 lx), water level dry | Switch mode to **`AI`**, wait **30 s** | **No** `[IRR] START`; relay stays OFF; `pump_trigger = NONE` |
| 2 | Same towel | Turn the lamp **off** (room light) | Within a few seconds: `[IRR] START AI soil=36%`, relay clicks ON, dashboard shows trigger `AI`. After 90 s: `[IRR] STOP AI ... dur=90s` |
| 3 | **Restart the hub.** Dry towel, soil **0–5 %**, lamp **on** | Wait for the C3 to reconnect (`node1_online = true`) | `[IRR] START AI soil=0%` — very dry soil is watered even under the lamp |
| 4 | **Restart the hub.** Damp towel, soil **30–35 %**, lamp off, spray the water-level sensor to **≥ 50 %** | Wait 30 s | **No** `[IRR] START` (blocked by the model and by the hub's `rain_stop`) |
| 5 | *(optional)* Same as 4 but a light spray so water level reads **20–45 %** | Wait 30 s | **No** `[IRR] START` — this one is the model's own rule (it stops from ~18 %); the hub's `rain_stop` (50 %) does not apply |

**Pass:** steps 1, 4 (and 5) never start the pump; steps 2 and 3 start it with trigger `AI`.

### Evidence to capture
- Serial log of each step showing the `[IRR] START AI` / `STOP AI` lines (or their absence).
- Screenshots of `http://<hub-ip>/` (or the CoreIOT dashboard) with soil, lux, water level and `pump_trigger` for each step.
- Video clip of steps 1 → 2: lamp on, nothing happens; lamp off, the relay clicks on. This is the clearest demo of the model for T04.

Save files to `report/evidence/`.

### Results

| Step | Soil (%) | Lux | Water level (%) | Expected | Observed (`[IRR]` line / relay) | Pass / Fail |
|---|---:|---:|---:|---|---|---|
| 1 | | | | No start | | |
| 2 | | | | Start (AI) | | |
| 3 | | | | Start (AI) | | |
| 4 | | | | No start | | |
| 5 | | | | No start | | |
