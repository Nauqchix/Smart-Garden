"""Custom Smart Garden Event Detection & Recording Dashboard backend (N06)."""

from contextlib import asynccontextmanager
import csv
from datetime import datetime, timezone
import io
import json
import os
from pathlib import Path
import sqlite3
import threading
import time
from typing import Any

from dotenv import load_dotenv
from fastapi import FastAPI, HTTPException, Query
from fastapi.responses import FileResponse, JSONResponse, StreamingResponse
from pydantic import BaseModel
import requests

load_dotenv()

BASE_DIR = Path(__file__).resolve().parent
DB_PATH = BASE_DIR / "events.db"
STATIC_INDEX = BASE_DIR / "static" / "index.html"

DATA_SOURCE = os.getenv("DATA_SOURCE", "esp32").strip().lower()
ESP32_HUB_URL = os.getenv("ESP32_HUB_URL", "http://192.168.1.100").rstrip("/")
COREIOT_BASE_URL = os.getenv("COREIOT_BASE_URL", "https://app.coreiot.io").rstrip("/")
COREIOT_USERNAME = os.getenv("COREIOT_USERNAME", "")
COREIOT_PASSWORD = os.getenv("COREIOT_PASSWORD", "")
COREIOT_DEVICE_ID = os.getenv("COREIOT_DEVICE_ID", "")
POLL_INTERVAL_SEC = max(2, int(os.getenv("POLL_INTERVAL_SEC", "5")))

_state_lock = threading.Lock()
_latest_telemetry: dict[str, Any] = {"status": "waiting_for_device"}
_prev_snapshot: dict[str, Any] = {}
_stop_event = threading.Event()
_coreiot_jwt: str | None = None


def init_db() -> None:
    with sqlite3.connect(DB_PATH) as conn:
        conn.execute(
            """
            CREATE TABLE IF NOT EXISTS events (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                ts TEXT NOT NULL,
                event_type TEXT NOT NULL,
                severity TEXT NOT NULL,
                message TEXT NOT NULL,
                payload_json TEXT NOT NULL
            )
            """
        )
        conn.commit()


def record_event(event_type: str, severity: str, message: str, payload: dict[str, Any]) -> None:
    ts = datetime.now(timezone.utc).isoformat(timespec="seconds")
    with sqlite3.connect(DB_PATH) as conn:
        conn.execute(
            "INSERT INTO events (ts, event_type, severity, message, payload_json) VALUES (?, ?, ?, ?, ?)",
            (ts, event_type, severity, message, json.dumps(payload)),
        )
        conn.commit()


def _coreiot_headers() -> dict[str, str]:
    global _coreiot_jwt
    if not _coreiot_jwt:
        resp = requests.post(
            f"{COREIOT_BASE_URL}/api/auth/login",
            json={"username": COREIOT_USERNAME, "password": COREIOT_PASSWORD},
            timeout=10,
        )
        resp.raise_for_status()
        _coreiot_jwt = resp.json()["token"]
    return {"X-Authorization": f"Bearer {_coreiot_jwt}"}


def _to_bool(val: Any) -> bool:
    if isinstance(val, bool):
        return val
    return str(val).strip().lower() in {"1", "true", "yes", "on"}


def fetch_telemetry() -> dict[str, Any]:
    if DATA_SOURCE == "coreiot":
        keys = "temp_c,air_hum_pct,soil_pct,light_pct,rain_pct,relay_on,auto_mode,ai_state,fw_version,c3_online"
        resp = requests.get(
            f"{COREIOT_BASE_URL}/api/plugins/telemetry/DEVICE/{COREIOT_DEVICE_ID}/values/timeseries",
            params={"keys": keys},
            headers=_coreiot_headers(),
            timeout=10,
        )
        if resp.status_code == 401:
            global _coreiot_jwt
            _coreiot_jwt = None
            resp = requests.get(
                f"{COREIOT_BASE_URL}/api/plugins/telemetry/DEVICE/{COREIOT_DEVICE_ID}/values/timeseries",
                params={"keys": keys},
                headers=_coreiot_headers(),
                timeout=10,
            )
        resp.raise_for_status()
        raw = resp.json()
        return {
            "temp_c": float(raw.get("temp_c", [{"value": 0}])[0]["value"]),
            "air_hum_pct": float(raw.get("air_hum_pct", [{"value": 0}])[0]["value"]),
            "soil_pct": int(float(raw.get("soil_pct", [{"value": 0}])[0]["value"])),
            "light_pct": int(float(raw.get("light_pct", [{"value": 0}])[0]["value"])),
            "rain_pct": int(float(raw.get("rain_pct", [{"value": 0}])[0]["value"])),
            "relay_on": _to_bool(raw.get("relay_on", [{"value": False}])[0]["value"]),
            "auto_mode": _to_bool(raw.get("auto_mode", [{"value": True}])[0]["value"]),
            "ai_state": str(raw.get("ai_state", [{"value": "NORMAL"}])[0]["value"]),
            "c3_online": _to_bool(raw.get("c3_online", [{"value": False}])[0]["value"]),
            "fw_version": str(raw.get("fw_version", [{"value": "unknown"}])[0]["value"]),
        }

    resp = requests.get(f"{ESP32_HUB_URL}/api/status", timeout=5)
    resp.raise_for_status()
    return resp.json()


def detect_and_store_events(curr: dict[str, Any]) -> None:
    global _prev_snapshot
    prev = _prev_snapshot

    rain_pct = int(curr.get("rain_pct", 0))
    temp_c = float(curr.get("temp_c", 0.0))
    soil_pct = int(curr.get("soil_pct", 0))
    relay_on = bool(curr.get("relay_on", False))
    ai_state = str(curr.get("ai_state", "NORMAL"))
    c3_online = bool(curr.get("c3_online", True))

    if rain_pct >= 70 and int(prev.get("rain_pct", 0)) < 70:
        record_event("FLOOD_ALERT", "CRITICAL", f"Heavy rain / high water level detected ({rain_pct}%)", curr)
    if temp_c >= 38.0 and float(prev.get("temp_c", 0.0)) < 38.0:
        record_event("HEAT_STRESS_ALERT", "MAJOR", f"High ambient temperature detected ({temp_c:.1f} C)", curr)
    if soil_pct <= 20 and int(prev.get("soil_pct", 100)) > 20:
        record_event("SOIL_DRY_ALERT", "MINOR", f"Critical low soil moisture ({soil_pct}%)", curr)

    if prev:
        if ai_state != prev.get("ai_state"):
            record_event("AI_STATE_CHANGED", "INFO", f"TinyML state changed: {prev.get('ai_state')} -> {ai_state}", curr)
        if relay_on != bool(prev.get("relay_on")):
            record_event("PUMP_STATE_CHANGED", "INFO", f"Water pump relay turned {'ON' if relay_on else 'OFF'}", curr)
        if not c3_online and bool(prev.get("c3_online", True)):
            record_event("FIELD_NODE_OFFLINE", "WARNING", "ESP32-C3 Field Node stopped reporting via ESP-NOW", curr)

    _prev_snapshot = dict(curr)


def poll_loop() -> None:
    while not _stop_event.is_set():
        try:
            data = fetch_telemetry()
            data["source"] = DATA_SOURCE
            data["updated_at"] = datetime.now(timezone.utc).isoformat(timespec="seconds")
            with _state_lock:
                _latest_telemetry.clear()
                _latest_telemetry.update(data)
            detect_and_store_events(data)
        except Exception as exc:
            with _state_lock:
                _latest_telemetry["error"] = str(exc)
        _stop_event.wait(POLL_INTERVAL_SEC)


@asynccontextmanager
async def lifespan(_: FastAPI):
    init_db()
    worker = threading.Thread(target=poll_loop, daemon=True)
    worker.start()
    yield
    _stop_event.set()


app = FastAPI(title="Smart Garden Event Dashboard (N06)", lifespan=lifespan)


class ControlRequest(BaseModel):
    relay: bool | None = None
    auto: bool | None = None


@app.get("/")
def index() -> FileResponse:
    return FileResponse(STATIC_INDEX)


@app.get("/api/live")
def get_live() -> JSONResponse:
    with _state_lock:
        return JSONResponse(dict(_latest_telemetry))


@app.get("/api/events")
def get_events(
    limit: int = Query(default=100, ge=1, le=1000),
    severity: str = Query(default="ALL"),
) -> JSONResponse:
    with sqlite3.connect(DB_PATH) as conn:
        conn.row_factory = sqlite3.Row
        if severity != "ALL":
            rows = conn.execute(
                "SELECT id, ts, event_type, severity, message, payload_json FROM events WHERE severity = ? ORDER BY id DESC LIMIT ?",
                (severity.upper(), limit),
            ).fetchall()
        else:
            rows = conn.execute(
                "SELECT id, ts, event_type, severity, message, payload_json FROM events ORDER BY id DESC LIMIT ?",
                (limit,),
            ).fetchall()
    return JSONResponse([dict(r) for r in rows])


@app.get("/api/events/export")
def export_events_csv() -> StreamingResponse:
    with sqlite3.connect(DB_PATH) as conn:
        rows = conn.execute(
            "SELECT id, ts, event_type, severity, message FROM events ORDER BY id DESC"
        ).fetchall()

    buf = io.StringIO()
    writer = csv.writer(buf)
    writer.writerow(["id", "timestamp_utc", "event_type", "severity", "message"])
    writer.writerows(rows)
    buf.seek(0)
    return StreamingResponse(
        iter([buf.getvalue()]),
        media_type="text/csv",
        headers={"Content-Disposition": "attachment; filename=garden_events.csv"},
    )


@app.post("/api/control")
def send_control(body: ControlRequest) -> JSONResponse:
    try:
        if DATA_SOURCE == "coreiot":
            if body.auto is not None:
                requests.post(
                    f"{COREIOT_BASE_URL}/api/rpc/oneway/{COREIOT_DEVICE_ID}",
                    json={"method": "setMode", "params": body.auto},
                    headers=_coreiot_headers(),
                    timeout=10,
                ).raise_for_status()
            if body.relay is not None:
                requests.post(
                    f"{COREIOT_BASE_URL}/api/rpc/oneway/{COREIOT_DEVICE_ID}",
                    json={"method": "setRelay", "params": body.relay},
                    headers=_coreiot_headers(),
                    timeout=10,
                ).raise_for_status()
        else:
            params: dict[str, str] = {}
            if body.auto is not None:
                params["auto"] = "1" if body.auto else "0"
            if body.relay is not None:
                params["relay"] = "1" if body.relay else "0"
            requests.post(f"{ESP32_HUB_URL}/api/control", params=params, timeout=5).raise_for_status()
        return JSONResponse({"ok": True})
    except Exception as exc:
        raise HTTPException(status_code=502, detail=str(exc)) from exc
