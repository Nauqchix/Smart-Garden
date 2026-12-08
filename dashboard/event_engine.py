"""Event detection, SQLite persistence, and demo simulation for Smart Garden (N06).

Aligned with ``coreiot/DEVICE_CONTRACT.md`` for both:
- ``sg-hub`` (ESP32-S3 DevKitC-1)
- ``sg-field-node`` (ESP32-C3 Tasmota via gateway)
"""

from __future__ import annotations

from contextlib import contextmanager
import csv
from dataclasses import dataclass
from datetime import datetime, timezone
import io
import json
from pathlib import Path
import sqlite3
from typing import Any, Iterator


def utc_now_iso() -> str:
    """Return an ISO-8601 UTC timestamp rounded to whole seconds."""
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


@dataclass(frozen=True)
class DetectedEvent:
    """Structured event emitted by ``EventDetector``."""

    device: str
    event_type: str
    severity: str
    status: str
    message: str
    payload: dict[str, Any]


class EventStore:
    """SQLite persistence for detected events and recent telemetry history."""

    def __init__(self, db_path: str | Path, max_history: int = 500) -> None:
        self.db_path = Path(db_path)
        self.max_history = max_history
        self._init_schema()

    @contextmanager
    def _connect(self) -> Iterator[sqlite3.Connection]:
        conn = sqlite3.connect(self.db_path)
        conn.row_factory = sqlite3.Row
        try:
            yield conn
        finally:
            conn.close()

    def _init_schema(self) -> None:
        self.db_path.parent.mkdir(parents=True, exist_ok=True)
        with self._connect() as conn:
            conn.execute(
                """
                CREATE TABLE IF NOT EXISTS events (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    ts TEXT NOT NULL,
                    device TEXT NOT NULL,
                    event_type TEXT NOT NULL,
                    severity TEXT NOT NULL,
                    status TEXT NOT NULL,
                    message TEXT NOT NULL,
                    payload_json TEXT NOT NULL
                )
                """
            )
            conn.execute(
                """
                CREATE TABLE IF NOT EXISTS telemetry_history (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    ts TEXT NOT NULL,
                    soil_pct INTEGER,
                    temperature REAL,
                    humidity REAL,
                    lux REAL,
                    relay_on INTEGER NOT NULL,
                    node1_power REAL,
                    node1_current REAL
                )
                """
            )
            conn.commit()

    def record_event(self, event: DetectedEvent, ts: str | None = None) -> int:
        stamp = ts or utc_now_iso()
        with self._connect() as conn:
            cur = conn.execute(
                """
                INSERT INTO events (ts, device, event_type, severity, status, message, payload_json)
                VALUES (?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    stamp,
                    event.device,
                    event.event_type,
                    event.severity,
                    event.status,
                    event.message,
                    json.dumps(event.payload, ensure_ascii=False),
                ),
            )
            conn.commit()
            return int(cur.lastrowid)

    def record_sample(
        self,
        hub: dict[str, Any],
        node1: dict[str, Any] | None = None,
        ts: str | None = None,
    ) -> None:
        stamp = ts or utc_now_iso()
        node1 = node1 or {}
        with self._connect() as conn:
            conn.execute(
                """
                INSERT INTO telemetry_history (
                    ts, soil_pct, temperature, humidity, lux, relay_on, node1_power, node1_current
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    stamp,
                    hub.get("soil_pct"),
                    hub.get("temperature") if hub.get("dht_ok", True) else None,
                    hub.get("humidity") if hub.get("dht_ok", True) else None,
                    hub.get("lux"),
                    1 if hub.get("relay_on") else 0,
                    node1.get("power"),
                    node1.get("current"),
                ),
            )
            conn.execute(
                """
                DELETE FROM telemetry_history
                WHERE id NOT IN (
                    SELECT id FROM telemetry_history ORDER BY id DESC LIMIT ?
                )
                """,
                (self.max_history,),
            )
            conn.commit()

    def list_events(
        self,
        limit: int = 100,
        severity: str = "ALL",
        device: str = "ALL",
        event_type: str = "ALL",
    ) -> list[dict[str, Any]]:
        clauses: list[str] = []
        params: list[Any] = []
        if severity and severity.upper() != "ALL":
            clauses.append("severity = ?")
            params.append(severity.upper())
        if device and device.upper() != "ALL":
            clauses.append("device = ?")
            params.append(device)
        if event_type and event_type.upper() != "ALL":
            clauses.append("event_type = ?")
            params.append(event_type.upper())

        where = f"WHERE {' AND '.join(clauses)}" if clauses else ""
        sql = (
            "SELECT id, ts, device, event_type, severity, status, message, payload_json "
            f"FROM events {where} ORDER BY id DESC LIMIT ?"
        )
        params.append(limit)
        with self._connect() as conn:
            rows = conn.execute(sql, params).fetchall()
        return [dict(row) for row in rows]

    def list_history(self, limit: int = 60) -> list[dict[str, Any]]:
        with self._connect() as conn:
            rows = conn.execute(
                """
                SELECT id, ts, soil_pct, temperature, humidity, lux, relay_on, node1_power, node1_current
                FROM telemetry_history ORDER BY id DESC LIMIT ?
                """,
                (limit,),
            ).fetchall()
        items = [dict(row) for row in rows]
        items.reverse()
        return items

    def stats(self) -> dict[str, Any]:
        with self._connect() as conn:
            total = int(conn.execute("SELECT COUNT(*) FROM events").fetchone()[0])
            sev_rows = conn.execute(
                "SELECT severity, COUNT(*) AS cnt FROM events GROUP BY severity"
            ).fetchall()
            type_rows = conn.execute(
                "SELECT event_type, COUNT(*) AS cnt FROM events GROUP BY event_type"
            ).fetchall()
        return {
            "total": total,
            "by_severity": {r["severity"]: int(r["cnt"]) for r in sev_rows},
            "by_type": {r["event_type"]: int(r["cnt"]) for r in type_rows},
        }

    def clear_events(self) -> int:
        with self._connect() as conn:
            cur = conn.execute("DELETE FROM events")
            conn.commit()
            return int(cur.rowcount)

    def export_csv(self) -> str:
        with self._connect() as conn:
            rows = conn.execute(
                "SELECT id, ts, device, event_type, severity, status, message FROM events ORDER BY id DESC"
            ).fetchall()
        buf = io.StringIO()
        writer = csv.writer(buf)
        writer.writerow(["id", "timestamp_utc", "device", "event_type", "severity", "status", "message"])
        for r in rows:
            writer.writerow([r["id"], r["ts"], r["device"], r["event_type"], r["severity"], r["status"], r["message"]])
        return buf.getvalue()


class EventDetector:
    """Stateful detector implementing all alarms and transition events in DEVICE_CONTRACT.md."""

    def __init__(self) -> None:
        self._alarms: dict[tuple[str, str], dict[str, Any]] = {}
        self._prev_hub: dict[str, Any] = {}
        self._prev_node1: dict[str, Any] = {}
        self._pump_started_at: float | None = None
        self._last_irr_ts: Any = None

    @property
    def active_alarms(self) -> list[dict[str, Any]]:
        return list(self._alarms.values())

    def _update_hysteresis(
        self,
        events: list[DetectedEvent],
        device: str,
        alarm_type: str,
        severity: str,
        raise_cond: bool,
        clear_cond: bool,
        raise_msg: str,
        clear_msg: str,
        payload: dict[str, Any],
    ) -> None:
        key = (device, alarm_type)
        active = key in self._alarms
        if not active and raise_cond:
            self._alarms[key] = {
                "device": device,
                "alarm_type": alarm_type,
                "severity": severity,
                "message": raise_msg,
                "since": utc_now_iso(),
            }
            events.append(
                DetectedEvent(
                    device=device,
                    event_type=alarm_type,
                    severity=severity,
                    status="RAISED",
                    message=raise_msg,
                    payload=payload,
                )
            )
        elif active and clear_cond:
            self._alarms.pop(key, None)
            events.append(
                DetectedEvent(
                    device=device,
                    event_type=f"{alarm_type}_CLEARED",
                    severity="INFO",
                    status="CLEARED",
                    message=clear_msg,
                    payload=payload,
                )
            )

    def evaluate(
        self,
        hub: dict[str, Any],
        node1: dict[str, Any] | None = None,
        now_monotonic: float | None = None,
    ) -> list[DetectedEvent]:
        """Compare current ``hub`` and ``node1`` snapshots with prior state and return events."""
        events: list[DetectedEvent] = []
        node1 = node1 or {}
        now_s = now_monotonic if now_monotonic is not None else datetime.now(timezone.utc).timestamp()

        min_soil = int(hub.get("min_soil", 40))
        soil_pct = hub.get("soil_pct")
        if soil_pct is not None:
            soil_val = int(soil_pct)
            self._update_hysteresis(
                events,
                device="sg-hub",
                alarm_type="DRY_SOIL",
                severity="CRITICAL",
                raise_cond=soil_val < min_soil,
                clear_cond=soil_val >= min_soil,
                raise_msg=f"Soil moisture dropped to {soil_val}% (threshold < {min_soil}%)",
                clear_msg=f"Soil moisture recovered to {soil_val}% (>= {min_soil}%)",
                payload={"soil_pct": soil_val, "min_soil": min_soil},
            )

        dht_ok = hub.get("dht_ok", True)
        self._update_hysteresis(
            events,
            device="sg-hub",
            alarm_type="DHT_ERROR",
            severity="MAJOR",
            raise_cond=dht_ok is False,
            clear_cond=dht_ok is True,
            raise_msg="Hub DHT11 sensor read failure (dht_ok=false)",
            clear_msg="Hub DHT11 sensor recovered (dht_ok=true)",
            payload={"dht_ok": dht_ok},
        )

        hub_temp = hub.get("temperature")
        if dht_ok and hub_temp is not None:
            temp_val = float(hub_temp)
            self._update_hysteresis(
                events,
                device="sg-hub",
                alarm_type="HEAT_STRESS",
                severity="MAJOR",
                raise_cond=temp_val > 38.0,
                clear_cond=temp_val < 35.0,
                raise_msg=f"Hub heat stress detected: {temp_val:.1f} C (> 38.0 C)",
                clear_msg=f"Hub temperature cooled to {temp_val:.1f} C (< 35.0 C)",
                payload={"temperature": temp_val},
            )

        if "node1_online" in hub and hub["node1_online"] is not None:
            n1_online = bool(hub["node1_online"])
            self._update_hysteresis(
                events,
                device="sg-hub",
                alarm_type="NODE1_OFFLINE",
                severity="WARNING",
                raise_cond=not n1_online,
                clear_cond=n1_online,
                raise_msg="Node 1 (sg-field-node) went offline",
                clear_msg="Node 1 (sg-field-node) is back online",
                payload={"node1_online": n1_online},
            )

        # Irrigation START / STOP detection (prefer explicit CoreIOT irr_event if new, else relay_on edge)
        irr_event = hub.get("irr_event")
        irr_ts = hub.get("irr_event_ts")
        handled_irr_from_cloud = False
        if irr_event in {"START", "STOP"} and irr_ts is not None and irr_ts != self._last_irr_ts:
            self._last_irr_ts = irr_ts
            handled_irr_from_cloud = True
            trig = hub.get("irr_trigger", hub.get("pump_trigger", "NONE"))
            irr_soil = hub.get("irr_soil", soil_pct)
            if irr_event == "START":
                self._pump_started_at = now_s
                events.append(
                    DetectedEvent(
                        device="sg-hub",
                        event_type="IRRIGATION_START",
                        severity="INFO",
                        status="EVENT",
                        message=f"Irrigation started ({trig}) at soil {irr_soil}%",
                        payload={"trigger": trig, "soil_pct": irr_soil},
                    )
                )
            else:
                dur = hub.get("irr_duration_s")
                if dur is None and self._pump_started_at is not None:
                    dur = max(0, int(round(now_s - self._pump_started_at)))
                self._pump_started_at = None
                events.append(
                    DetectedEvent(
                        device="sg-hub",
                        event_type="IRRIGATION_STOP",
                        severity="INFO",
                        status="EVENT",
                        message=f"Irrigation stopped ({trig}) after {dur or 0}s, soil {irr_soil}%",
                        payload={"trigger": trig, "duration_s": dur or 0, "soil_pct": irr_soil},
                    )
                )

        if "relay_on" in hub:
            relay_on = bool(hub["relay_on"])
            if not self._prev_hub:
                if relay_on:
                    self._pump_started_at = now_s
            elif not handled_irr_from_cloud and relay_on != bool(self._prev_hub.get("relay_on")):
                trig = hub.get("pump_trigger", "NONE")
                if relay_on:
                    self._pump_started_at = now_s
                    events.append(
                        DetectedEvent(
                            device="sg-hub",
                            event_type="IRRIGATION_START",
                            severity="INFO",
                            status="EVENT",
                            message=f"Pump turned ON ({trig}) at soil {soil_pct}%",
                            payload={"trigger": trig, "soil_pct": soil_pct},
                        )
                    )
                else:
                    dur = (
                        max(0, int(round(now_s - self._pump_started_at)))
                        if self._pump_started_at is not None
                        else 0
                    )
                    self._pump_started_at = None
                    events.append(
                        DetectedEvent(
                            device="sg-hub",
                            event_type="IRRIGATION_STOP",
                            severity="INFO",
                            status="EVENT",
                            message=f"Pump turned OFF after {dur}s, soil {soil_pct}%",
                            payload={"trigger": trig, "duration_s": dur, "soil_pct": soil_pct},
                        )
                    )

        if self._prev_hub:
            mode = hub.get("mode")
            prev_mode = self._prev_hub.get("mode")
            if mode and prev_mode and mode != prev_mode:
                events.append(
                    DetectedEvent(
                        device="sg-hub",
                        event_type="MODE_CHANGED",
                        severity="INFO",
                        status="EVENT",
                        message=f"Irrigation mode changed: {prev_mode} -> {mode}",
                        payload={"from": prev_mode, "to": mode},
                    )
                )

            gstate = hub.get("garden_state")
            prev_gstate = self._prev_hub.get("garden_state")
            if gstate and prev_gstate and gstate != prev_gstate:
                events.append(
                    DetectedEvent(
                        device="sg-hub",
                        event_type="GARDEN_STATE_CHANGED",
                        severity="INFO",
                        status="EVENT",
                        message=f"Garden state changed: {prev_gstate} -> {gstate}",
                        payload={"from": prev_gstate, "to": gstate},
                    )
                )

        self._prev_hub = dict(hub)

        # Node 1 (sg-field-node) evaluations
        if node1:
            n1_temp = node1.get("temperature")
            if n1_temp is not None:
                n1_tval = float(n1_temp)
                self._update_hysteresis(
                    events,
                    device="sg-field-node",
                    alarm_type="HEAT_STRESS",
                    severity="MAJOR",
                    raise_cond=n1_tval > 38.0,
                    clear_cond=n1_tval < 35.0,
                    raise_msg=f"Node 1 heat stress detected: {n1_tval:.1f} C (> 38.0 C)",
                    clear_msg=f"Node 1 temperature cooled to {n1_tval:.1f} C (< 35.0 C)",
                    payload={"temperature": n1_tval},
                )

            n1_curr = node1.get("current")
            if n1_curr is not None:
                cval = float(n1_curr)
                self._update_hysteresis(
                    events,
                    device="sg-field-node",
                    alarm_type="OVER_CURRENT",
                    severity="MAJOR",
                    raise_cond=cval > 1.0,
                    clear_cond=cval < 0.8,
                    raise_msg=f"Node 1 over-current detected: {cval:.3f} A (> 1.0 A)",
                    clear_msg=f"Node 1 current normalized: {cval:.3f} A (< 0.8 A)",
                    payload={"current": cval, "power": node1.get("power")},
                )

            if self._prev_node1 and "relay_on" in node1:
                n1_relay = bool(node1["relay_on"])
                if n1_relay != bool(self._prev_node1.get("relay_on")):
                    events.append(
                        DetectedEvent(
                            device="sg-field-node",
                            event_type="NODE1_RELAY_CHANGED",
                            severity="INFO",
                            status="EVENT",
                            message=f"Node 1 relay turned {'ON' if n1_relay else 'OFF'}",
                            payload={"relay_on": n1_relay},
                        )
                    )
            self._prev_node1 = dict(node1)

        return events


class DemoSimulator:
    """Deterministic cyclic telemetry generator for offline UI verification (DATA_SOURCE=demo)."""

    def __init__(self) -> None:
        self.tick = 0
        self.mode = "AUTO"
        self.min_soil = 40
        self.max_soil = 80
        self.pump_on = False
        self.pump_trigger = "NONE"
        self.node1_relay = False
        self._soil = 52
        self._manual_override = False

    def apply_control(
        self,
        pump: bool | None = None,
        mode: str | None = None,
        node1_relay: bool | None = None,
    ) -> None:
        if mode is not None and mode in {"MANUAL", "AUTO", "SCHEDULE", "AI"}:
            self.mode = mode
            if mode != "MANUAL":
                self._manual_override = False
        if pump is not None:
            self.pump_on = pump
            self.pump_trigger = "MANUAL" if pump else "NONE"
            self._manual_override = True
            self.mode = "MANUAL"
        if node1_relay is not None:
            self.node1_relay = node1_relay

    def step(self) -> tuple[dict[str, Any], dict[str, Any]]:
        self.tick += 1
        phase = self.tick % 24

        # Simulate temperature wave hitting >38 C around phase 13-15
        temp = 31.0 + (9.0 if 12 <= phase <= 15 else 2.5 if 9 <= phase <= 17 else 0.0)
        humidity = max(38, int(round(72 - (temp - 30.0) * 2.5)))
        lux = 32500 if 11 <= phase <= 16 else 14200

        # Simulate soil drying and AUTO watering recovery
        if not self.pump_on:
            self._soil = max(30, self._soil - 4)
        else:
            self._soil = min(70, self._soil + 6)

        if not self._manual_override and self.mode in {"AUTO", "AI"}:
            midpoint = (self.min_soil + self.max_soil) // 2
            if not self.pump_on and self._soil <= self.min_soil:
                self.pump_on = True
                self.pump_trigger = "AI" if self.mode == "AI" else "PROFILE"
            elif self.pump_on and self._soil >= midpoint:
                self.pump_on = False
                self.pump_trigger = "NONE"

        n1_online = phase not in {18, 19}
        if temp > 38.0:
            gstate = "HEAT_STRESS"
        elif self.pump_on:
            gstate = "WATERING"
        elif self._soil < self.min_soil:
            gstate = "NEED_WATER"
        elif not n1_online:
            gstate = "NODE_OFFLINE"
        else:
            gstate = "NORMAL"

        hub = {
            "soil_pct": self._soil,
            "soil_raw": int(4095 - (self._soil / 100.0) * (4095 - 1200)),
            "temperature": round(temp, 1),
            "humidity": humidity,
            "dht_ok": True,
            "lux": lux,
            "relay_on": self.pump_on,
            "mode": self.mode,
            "pump_trigger": self.pump_trigger,
            "next_irrigation": "06:00 (SCHEDULE, 300 s)" if self.mode == "SCHEDULE" else "-",
            "garden_state": gstate,
            "node1_online": n1_online,
            "fw_version": "2.0.0-demo",
            "rssi": -54,
            "uptime_s": self.tick * 5,
            "free_heap": 215040,
            "mqtt": True,
            "min_soil": self.min_soil,
            "max_soil": self.max_soil,
        }

        n1_current = 1.12 if phase == 16 else (0.35 if self.node1_relay else 0.025)
        n1_voltage = 5.04
        node1 = {
            "online": n1_online,
            "temperature": round(temp - 0.8, 1),
            "humidity": min(95, humidity + 3),
            "voltage": n1_voltage,
            "current": round(n1_current, 3),
            "power": round(n1_voltage * n1_current, 2),
            "relay_on": self.node1_relay,
            "rssi": -61,
        }
        return hub, node1
