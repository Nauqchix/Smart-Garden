# Hardware Test Procedures

Step-by-step test scenarios run on the real hardware. Each scenario lists the expected result and the evidence to capture for **Section 4 (Measurement and Testing)** of the report and the demo video.

| ID | Scenario | Element |
|---|---|---|
| [TC-N06-01](#tc-n06-01--hub-offline-alarm-lan-mode) | Hub offline alarm (LAN mode) | `N06` |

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
