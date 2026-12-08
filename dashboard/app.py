"""Custom Smart Garden Event Detection & Recording Dashboard backend (N06)."""

from __future__ import annotations

from contextlib import asynccontextmanager
import os
from pathlib import Path
import threading
import time
from typing import Any

from dotenv import load_dotenv
from fastapi import FastAPI, HTTPException, Query
from fastapi.responses import FileResponse, JSONResponse, StreamingResponse
from pydantic import BaseModel
import requests

from event_engine import DemoSimulator, EventDetector, EventStore, utc_now_iso

load_dotenv()

BASE_DIR = Path(__file__).resolve().parent
DB_PATH = BASE_DIR / "events.db"
STATIC_INDEX = BASE_DIR / "static" / "index.html"

DATA_SOURCE = os.getenv("DATA_SOURCE", "esp32").strip().lower()
ESP32_HUB_URL = os.getenv("ESP32_HUB_URL", "http://192.168.1.100").rstrip("/")
TASMOTA_HOST = os.getenv("TASMOTA_HOST", "").strip()
TASMOTA_PASSWORD = os.getenv("TASMOTA_PASSWORD", "").strip()

COREIOT_BASE_URL = os.getenv("COREIOT_BASE_URL", "https://app.coreiot.io").rstrip("/")
COREIOT_USERNAME = os.getenv("COREIOT_USERNAME", "")
COREIOT_PASSWORD = os.getenv("COREIOT_PASSWORD", "")
COREIOT_HUB_DEVICE_ID = os.getenv("COREIOT_HUB_DEVICE_ID", "")
COREIOT_FIELD_DEVICE_ID = os.getenv("COREIOT_FIELD_DEVICE_ID", "")
POLL_INTERVAL_SEC = max(2, int(os.getenv("POLL_INTERVAL_SEC", "5")))

HUB_TELEMETRY_KEYS = ",".join(
    [
        "soil_pct",
        "soil_raw",
        "temperature",
        "humidity",
        "dht_ok",
        "lux",
        "relay_on",
        "mode",
        "pump_trigger",
        "next_irrigation",
        "garden_state",
        "node1_online",
        "fw_version",
        "rssi",
        "uptime_s",
        "free_heap",
        "irr_event",
        "irr_trigger",
        "irr_soil",
        "irr_duration_s",
    ]
)
FIELD_TELEMETRY_KEYS = "temperature,humidity,voltage,current,power,relay_on,rssi"


def _to_bool(val: Any) -> bool:
    if isinstance(val, bool):
        return val
    return str(val).strip().lower() in {"1", "true", "yes", "on"}


def _to_int(val: Any, default: int = 0) -> int:
    try:
        return int(round(float(val)))
    except (TypeError, ValueError):
        return default


def _to_float(val: Any, default: float = 0.0) -> float:
    try:
        return float(val)
    except (TypeError, ValueError):
        return default


class CoreIotClient:
    """Thin CoreIOT REST + RPC helper with automatic JWT refresh."""

    def __init__(self) -> None:
        self._jwt: str | None = None
        self._lock = threading.Lock()

    def _login(self) -> str:
        if not COREIOT_USERNAME or not COREIOT_PASSWORD:
            raise RuntimeError("Missing COREIOT_USERNAME / COREIOT_PASSWORD in .env")
        resp = requests.post(
            f"{COREIOT_BASE_URL}/api/auth/login",
            json={"username": COREIOT_USERNAME, "password": COREIOT_PASSWORD},
            timeout=10,
        )
        resp.raise_for_status()
        self._jwt = resp.json()["token"]
        return self._jwt

    def _request(self, method: str, path: str, **kwargs: Any) -> requests.Response:
        with self._lock:
            token = self._jwt or self._login()
        headers = kwargs.pop("headers", {})
        headers["X-Authorization"] = f"Bearer {token}"
        resp = requests.request(method, f"{COREIOT_BASE_URL}{path}", headers=headers, timeout=10, **kwargs)
        if resp.status_code == 401:
            with self._lock:
                token = self._login()
            headers["X-Authorization"] = f"Bearer {token}"
            resp = requests.request(method, f"{COREIOT_BASE_URL}{path}", headers=headers, timeout=10, **kwargs)
        resp.raise_for_status()
        return resp

    def fetch_timeseries(self, device_id: str, keys: str) -> dict[str, tuple[Any, Any]]:
        resp = self._request(
            "GET",
            f"/api/plugins/telemetry/DEVICE/{device_id}/values/timeseries",
            params={"keys": keys},
        )
        raw = resp.json()
        return {k: (vals[0]["value"], vals[0].get("ts")) for k, vals in raw.items() if vals}

    def fetch_shared_attributes(self, device_id: str) -> dict[str, Any]:
        resp = self._request(
            "GET",
            f"/api/plugins/telemetry/DEVICE/{device_id}/values/attributes/SHARED_SCOPE",
        )
        return {item["key"]: item["value"] for item in resp.json()}

    def send_rpc(self, device_id: str, method: str, params: Any) -> None:
        self._request(
            "POST",
            f"/api/rpc/oneway/{device_id}",
            json={"method": method, "params": params},
        )


coreiot_client = CoreIotClient()
store = EventStore(DB_PATH)
detector = EventDetector()
demo_sim = DemoSimulator()

_state_lock = threading.Lock()
_live_state: dict[str, Any] = {
    "hub": {},
    "node1": {},
    "active_alarms": [],
    "meta": {"source": DATA_SOURCE, "updated_at": None, "error": None},
}
_stop_event = threading.Event()


def _tasmota_cmd(cmnd: str) -> dict[str, Any]:
    auth = f"&user=admin&password={TASMOTA_PASSWORD}" if TASMOTA_PASSWORD else ""
    resp = requests.get(f"http://{TASMOTA_HOST}/cm?cmnd={cmnd}{auth}", timeout=3)
    resp.raise_for_status()
    return resp.json()


def _poll_tasmota_lan() -> dict[str, Any]:
    if not TASMOTA_HOST:
        return {}
    sns = _tasmota_cmd("Status%2010").get("StatusSNS", {})
    sts = _tasmota_cmd("Status%2011").get("StatusSTS", {})
    dht = sns.get("DHT11", {})
    ina = sns.get("INA219", {})
    power_str = sts.get("POWER1") or sts.get("POWER") or "OFF"
    return {
        "online": True,
        "temperature": _to_float(dht.get("Temperature")) if "Temperature" in dht else None,
        "humidity": _to_int(dht.get("Humidity")) if "Humidity" in dht else None,
        "voltage": _to_float(ina.get("Voltage")) if "Voltage" in ina else None,
        "current": _to_float(ina.get("Current")) if "Current" in ina else None,
        "power": _to_float(ina.get("Power")) if "Power" in ina else None,
        "relay_on": str(power_str).upper() == "ON",
        "rssi": _to_int(sts.get("Wifi", {}).get("Signal"), 0),
    }


def fetch_snapshot() -> tuple[dict[str, Any], dict[str, Any]]:
    if DATA_SOURCE == "demo":
        return demo_sim.step()

    if DATA_SOURCE == "coreiot":
        if not COREIOT_HUB_DEVICE_ID:
            raise RuntimeError("Missing COREIOT_HUB_DEVICE_ID in .env")
        ts_map = coreiot_client.fetch_timeseries(COREIOT_HUB_DEVICE_ID, HUB_TELEMETRY_KEYS)
        attrs = coreiot_client.fetch_shared_attributes(COREIOT_HUB_DEVICE_ID)

        def val(key: str, default: Any = None) -> Any:
            return ts_map[key][0] if key in ts_map else default

        hub: dict[str, Any] = {
            "soil_pct": _to_int(val("soil_pct", 0)),
            "soil_raw": _to_int(val("soil_raw", 0)),
            "dht_ok": _to_bool(val("dht_ok", True)),
            "relay_on": _to_bool(val("relay_on", False)),
            "mode": str(val("mode", "AUTO")),
            "pump_trigger": str(val("pump_trigger", "NONE")),
            "next_irrigation": str(val("next_irrigation", "-")),
            "garden_state": str(val("garden_state", "NORMAL")),
            "fw_version": str(val("fw_version", "unknown")),
            "rssi": _to_int(val("rssi", 0)),
            "uptime_s": _to_int(val("uptime_s", 0)),
            "free_heap": _to_int(val("free_heap", 0)),
            "min_soil": _to_int(attrs.get("min_soil", 40), 40),
            "max_soil": _to_int(attrs.get("max_soil", 80), 80),
            "schedule": str(attrs.get("schedule", "")),
            "mqtt": True,
        }
        if "temperature" in ts_map:
            hub["temperature"] = _to_float(val("temperature"))
        if "humidity" in ts_map:
            hub["humidity"] = _to_int(val("humidity"))
        if "lux" in ts_map:
            hub["lux"] = _to_int(val("lux"))
        if "node1_online" in ts_map:
            hub["node1_online"] = _to_bool(val("node1_online"))
        if "irr_event" in ts_map:
            hub["irr_event"] = str(ts_map["irr_event"][0])
            hub["irr_event_ts"] = ts_map["irr_event"][1]
            hub["irr_trigger"] = str(val("irr_trigger", hub["pump_trigger"]))
            hub["irr_soil"] = _to_int(val("irr_soil", hub["soil_pct"]))
            if "irr_duration_s" in ts_map:
                hub["irr_duration_s"] = _to_int(val("irr_duration_s"))

        node1: dict[str, Any] = {}
        if COREIOT_FIELD_DEVICE_ID:
            n1_map = coreiot_client.fetch_timeseries(COREIOT_FIELD_DEVICE_ID, FIELD_TELEMETRY_KEYS)

            def n1v(key: str, default: Any = None) -> Any:
                return n1_map[key][0] if key in n1_map else default

            node1 = {
                "online": hub.get("node1_online", True),
                "temperature": _to_float(n1v("temperature")) if "temperature" in n1_map else None,
                "humidity": _to_int(n1v("humidity")) if "humidity" in n1_map else None,
                "voltage": _to_float(n1v("voltage")) if "voltage" in n1_map else None,
                "current": _to_float(n1v("current")) if "current" in n1_map else None,
                "power": _to_float(n1v("power")) if "power" in n1_map else None,
                "relay_on": _to_bool(n1v("relay_on", False)),
                "rssi": _to_int(n1v("rssi", 0)),
            }
        return hub, node1

    # Default: direct LAN polling against ESP32-S3 local WebServer (+ optional Tasmota HTTP)
    resp = requests.get(f"{ESP32_HUB_URL}/api/status", timeout=5)
    resp.raise_for_status()
    hub = resp.json()
    node1 = {}
    if TASMOTA_HOST:
        try:
            node1 = _poll_tasmota_lan()
        except Exception:
            node1 = {"online": False}
    return hub, node1


def process_cycle() -> None:
    hub, node1 = fetch_snapshot()
    events = detector.evaluate(hub, node1, now_monotonic=time.monotonic())
    stamp = utc_now_iso()
    for ev in events:
        store.record_event(ev, ts=stamp)
    store.record_sample(hub, node1, ts=stamp)
    with _state_lock:
        _live_state["hub"] = hub
        _live_state["node1"] = node1
        _live_state["active_alarms"] = detector.active_alarms
        _live_state["meta"] = {"source": DATA_SOURCE, "updated_at": stamp, "error": None}


def poll_loop() -> None:
    while not _stop_event.is_set():
        try:
            process_cycle()
        except Exception as exc:
            with _state_lock:
                _live_state["meta"]["source"] = DATA_SOURCE
                _live_state["meta"]["error"] = str(exc)
        _stop_event.wait(POLL_INTERVAL_SEC)


@asynccontextmanager
async def lifespan(_: FastAPI):
    worker = threading.Thread(target=poll_loop, daemon=True)
    worker.start()
    yield
    _stop_event.set()


app = FastAPI(title="Smart Garden Event Dashboard (N06)", lifespan=lifespan)


class ControlRequest(BaseModel):
    pump: bool | None = None
    mode: str | None = None
    node1_relay: bool | None = None


@app.get("/")
def index() -> FileResponse:
    return FileResponse(STATIC_INDEX)


@app.get("/api/live")
def get_live() -> JSONResponse:
    with _state_lock:
        return JSONResponse(dict(_live_state))


@app.get("/api/history")
def get_history(limit: int = Query(default=60, ge=5, le=500)) -> JSONResponse:
    return JSONResponse(store.list_history(limit=limit))


@app.get("/api/events")
def get_events(
    limit: int = Query(default=100, ge=1, le=1000),
    severity: str = Query(default="ALL"),
    device: str = Query(default="ALL"),
    event_type: str = Query(default="ALL"),
) -> JSONResponse:
    return JSONResponse(
        store.list_events(limit=limit, severity=severity, device=device, event_type=event_type)
    )


@app.get("/api/events/stats")
def get_event_stats() -> JSONResponse:
    data = store.stats()
    with _state_lock:
        data["active_alarms"] = list(_live_state["active_alarms"])
    return JSONResponse(data)


@app.get("/api/events/export")
def export_events_csv() -> StreamingResponse:
    csv_text = store.export_csv()
    return StreamingResponse(
        iter([csv_text]),
        media_type="text/csv",
        headers={"Content-Disposition": "attachment; filename=smart_garden_events.csv"},
    )


@app.post("/api/events/clear")
def clear_events() -> JSONResponse:
    deleted = store.clear_events()
    return JSONResponse({"ok": True, "deleted": deleted})


@app.post("/api/control")
def send_control(body: ControlRequest) -> JSONResponse:
    mode_val = body.mode.upper() if body.mode else None
    if mode_val is not None and mode_val not in {"MANUAL", "AUTO", "SCHEDULE", "AI"}:
        raise HTTPException(status_code=400, detail="mode must be MANUAL, AUTO, SCHEDULE, or AI")

    try:
        if DATA_SOURCE == "demo":
            demo_sim.apply_control(pump=body.pump, mode=mode_val, node1_relay=body.node1_relay)
            process_cycle()
        elif DATA_SOURCE == "coreiot":
            if mode_val is not None:
                coreiot_client.send_rpc(COREIOT_HUB_DEVICE_ID, "setMode", mode_val)
            if body.pump is not None:
                coreiot_client.send_rpc(COREIOT_HUB_DEVICE_ID, "setPump", body.pump)
            if body.node1_relay is not None:
                if not COREIOT_FIELD_DEVICE_ID:
                    raise RuntimeError("Missing COREIOT_FIELD_DEVICE_ID for Node 1 RPC")
                coreiot_client.send_rpc(COREIOT_FIELD_DEVICE_ID, "setRelay", body.node1_relay)
        else:
            if mode_val is not None:
                requests.post(f"{ESP32_HUB_URL}/api/mode", params={"m": mode_val}, timeout=5).raise_for_status()
            if body.pump is not None:
                requests.post(
                    f"{ESP32_HUB_URL}/api/pump",
                    params={"on": "1" if body.pump else "0"},
                    timeout=5,
                ).raise_for_status()
            if body.node1_relay is not None:
                if not TASMOTA_HOST:
                    raise RuntimeError("Missing TASMOTA_HOST in .env for direct Node 1 control")
                _tasmota_cmd("Power1%20On" if body.node1_relay else "Power1%20Off")
            process_cycle()
        return JSONResponse({"ok": True})
    except HTTPException:
        raise
    except Exception as exc:
        raise HTTPException(status_code=502, detail=str(exc)) from exc
