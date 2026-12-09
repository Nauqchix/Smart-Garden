"""Unit tests for Smart Garden event detection, persistence, and demo simulator (N06)."""

import csv
import io
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from event_engine import DemoSimulator, EventDetector, EventStore, telemetry_age_s  # noqa: E402


class TestEventDetector(unittest.TestCase):
    def setUp(self) -> None:
        self.det = EventDetector()
        self.base_hub = {
            "soil_pct": 55,
            "min_soil": 40,
            "temperature": 30.0,
            "humidity": 65,
            "dht_ok": True,
            "lux": 12000,
            "rain_pct": 0,
            "relay_on": False,
            "mode": "AUTO",
            "pump_trigger": "NONE",
            "garden_state": "NORMAL",
            "node1_online": True,
        }
        self.base_n1 = {
            "online": True,
            "soil_pct": 55,
            "rain_pct": 0,
            "relay_on": False,
        }

    def test_dry_soil_uses_dynamic_min_soil(self) -> None:
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=1.0)
        dry = {**self.base_hub, "soil_pct": 38, "min_soil": 40}
        evs = self.det.evaluate(dry, self.base_n1, now_monotonic=2.0)
        self.assertEqual([e.event_type for e in evs], ["DRY_SOIL"])
        self.assertEqual(evs[0].severity, "CRITICAL")
        self.assertEqual(len(self.det.active_alarms), 1)

        recovered = {**self.base_hub, "soil_pct": 45, "min_soil": 40}
        evs2 = self.det.evaluate(recovered, self.base_n1, now_monotonic=3.0)
        self.assertEqual([e.event_type for e in evs2], ["DRY_SOIL_CLEARED"])
        self.assertEqual(len(self.det.active_alarms), 0)

    def test_dry_soil_ignores_sensor_jitter_around_threshold(self) -> None:
        readings = [41, 39, 40, 39, 41, 39, 40, 39, 41, 40]
        events = []
        for i, soil in enumerate(readings):
            events += self.det.evaluate({**self.base_hub, "soil_pct": soil}, self.base_n1, now_monotonic=float(i))
        self.assertEqual([e.event_type for e in events if e.event_type.startswith("DRY_SOIL")], ["DRY_SOIL"])
        self.assertIn("DRY_SOIL", [a["alarm_type"] for a in self.det.active_alarms])

    def test_dry_soil_clears_only_three_points_above_min_soil(self) -> None:
        self.det.evaluate({**self.base_hub, "soil_pct": 38}, self.base_n1, now_monotonic=1.0)
        evs = self.det.evaluate({**self.base_hub, "soil_pct": 42}, self.base_n1, now_monotonic=2.0)
        self.assertNotIn("DRY_SOIL_CLEARED", [e.event_type for e in evs])

        evs = self.det.evaluate({**self.base_hub, "soil_pct": 43}, self.base_n1, now_monotonic=3.0)
        cleared = [e for e in evs if e.event_type == "DRY_SOIL_CLEARED"]
        self.assertEqual(len(cleared), 1)
        self.assertIn(">= 43%", cleared[0].message)

    def test_flood_risk_and_heat_stress_hysteresis(self) -> None:
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=1.0)
        storm_hub = {**self.base_hub, "temperature": 38.5, "rain_pct": 75}
        storm_n1 = {**self.base_n1, "rain_pct": 75}
        evs = self.det.evaluate(storm_hub, storm_n1, now_monotonic=2.0)
        self.assertEqual({(e.device, e.event_type) for e in evs}, {
            ("sg-field-node", "FLOOD_RISK"),
            ("sg-hub", "HEAT_STRESS"),
        })

        # 55% rain and 36.0 C stay inside hysteresis bands (must NOT clear)
        mid_hub = {**self.base_hub, "temperature": 36.0, "rain_pct": 55}
        mid_n1 = {**self.base_n1, "rain_pct": 55}
        self.assertEqual(self.det.evaluate(mid_hub, mid_n1, now_monotonic=3.0), [])
        self.assertEqual(len(self.det.active_alarms), 2)

        # Below 50% rain and <35.0 C clear both alarms
        cool_hub = {**self.base_hub, "temperature": 34.5, "rain_pct": 20}
        cool_n1 = {**self.base_n1, "rain_pct": 20}
        evs_clear = self.det.evaluate(cool_hub, cool_n1, now_monotonic=4.0)
        self.assertEqual({e.event_type for e in evs_clear}, {"FLOOD_RISK_CLEARED", "HEAT_STRESS_CLEARED"})
        self.assertEqual(len(self.det.active_alarms), 0)

    def test_dht_error_node1_offline_and_relay_sync(self) -> None:
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=1.0)
        fault_hub = {**self.base_hub, "node1_online": False, "dht_ok": False}
        fault_n1 = {**self.base_n1, "online": False, "relay_on": True}
        evs = self.det.evaluate(fault_hub, fault_n1, now_monotonic=2.0)
        self.assertEqual({(e.device, e.event_type) for e in evs}, {
            ("sg-hub", "DHT_ERROR"),
            ("sg-hub", "NODE1_OFFLINE"),
            ("sg-field-node", "NODE1_RELAY_CHANGED"),
        })

        evs_ok = self.det.evaluate(self.base_hub, {**self.base_n1, "relay_on": True}, now_monotonic=3.0)
        self.assertEqual({e.event_type for e in evs_ok}, {"DHT_ERROR_CLEARED", "NODE1_OFFLINE_CLEARED"})

    def test_irrigation_start_stop_mode_and_state_transitions(self) -> None:
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=10.0)
        start_hub = {
            **self.base_hub,
            "relay_on": True,
            "pump_trigger": "PROFILE",
            "mode": "MANUAL",
            "garden_state": "WATERING",
        }
        evs1 = self.det.evaluate(start_hub, self.base_n1, now_monotonic=15.0)
        self.assertEqual([e.event_type for e in evs1], [
            "IRRIGATION_START",
            "MODE_CHANGED",
            "GARDEN_STATE_CHANGED",
        ])

        stop_hub = {**start_hub, "relay_on": False, "pump_trigger": "NONE", "garden_state": "NORMAL"}
        evs2 = self.det.evaluate(stop_hub, self.base_n1, now_monotonic=45.0)
        stop_ev = next(e for e in evs2 if e.event_type == "IRRIGATION_STOP")
        self.assertEqual(stop_ev.payload["duration_s"], 30)

    def _firmware_hub(self, soil: int, **extra) -> dict:
        """Hub snapshot whose garden_state follows main.cpp gardenState(): NEED_WATER exactly at soil < min_soil."""
        return {**self.base_hub, "soil_pct": soil,
                "garden_state": "NEED_WATER" if soil < 40 else "NORMAL", **extra}

    def _state_changes(self, events) -> list:
        return [(e.payload["from"], e.payload["to"]) for e in events if e.event_type == "GARDEN_STATE_CHANGED"]

    def test_garden_state_ignores_need_water_jitter_around_min_soil(self) -> None:
        events = []
        for i, soil in enumerate([45, 39, 40, 39, 41, 39, 42, 39, 43]):
            events += self.det.evaluate(self._firmware_hub(soil), self.base_n1, now_monotonic=float(i))
        self.assertEqual(self._state_changes(events), [("NORMAL", "NEED_WATER"), ("NEED_WATER", "NORMAL")])

    def test_garden_state_need_water_to_watering_is_not_held(self) -> None:
        self.det.evaluate(self._firmware_hub(45), self.base_n1, now_monotonic=0.0)
        self.det.evaluate(self._firmware_hub(38), self.base_n1, now_monotonic=1.0)
        evs = self.det.evaluate(self._firmware_hub(39, garden_state="WATERING"), self.base_n1, now_monotonic=2.0)
        self.assertEqual(self._state_changes(evs), [("NEED_WATER", "WATERING")])

    def test_hub_offline_raised_only_after_grace_period(self) -> None:
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=0.0)
        self.assertEqual(self.det.report_hub_down("timeout", now_monotonic=5.0), [])
        self.assertEqual(self.det.report_hub_down("timeout", now_monotonic=15.0), [])

        evs = self.det.report_hub_down("timeout", now_monotonic=20.0)
        self.assertEqual([(e.device, e.event_type, e.severity, e.status) for e in evs],
                         [("sg-hub", "HUB_OFFLINE", "CRITICAL", "RAISED")])
        self.assertIn("timeout", evs[0].message)
        self.assertIn(("sg-hub", "HUB_OFFLINE"),
                      {(a["device"], a["alarm_type"]) for a in self.det.active_alarms})

        # still down: no duplicate RAISED event
        self.assertEqual(self.det.report_hub_down("timeout", now_monotonic=25.0), [])

    def test_hub_offline_cleared_when_data_returns(self) -> None:
        self.det.report_hub_down("refused", now_monotonic=0.0)
        self.det.report_hub_down("refused", now_monotonic=15.0)
        evs = self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=20.0)
        self.assertIn("HUB_OFFLINE_CLEARED", [e.event_type for e in evs])
        self.assertEqual(self.det.active_alarms, [])

    def test_hub_offline_grace_restarts_after_successful_poll(self) -> None:
        self.det.report_hub_down("timeout", now_monotonic=0.0)
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=10.0)
        # 15 s after the FIRST failure, but only 5 s into the new outage
        self.assertEqual(self.det.report_hub_down("timeout", now_monotonic=15.0), [])


class TestTelemetryAge(unittest.TestCase):
    def test_age_uses_newest_timestamp(self) -> None:
        ts_map = {"soil_pct": (55, 1_000_000), "mode": ("AUTO", 1_020_000)}
        self.assertEqual(telemetry_age_s(ts_map, now_ms=1_050_000), 30.0)

    def test_age_is_none_without_timestamps(self) -> None:
        self.assertIsNone(telemetry_age_s({}, now_ms=1_050_000))
        self.assertIsNone(telemetry_age_s({"mode": ("AUTO", None)}, now_ms=1_050_000))


class TestEventStoreAndSimulator(unittest.TestCase):
    def test_store_crud_filtering_pruning_and_csv(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            store = EventStore(Path(tmp) / "events.db", max_history=5)
            det = EventDetector()
            sim = DemoSimulator()

            for idx in range(24):
                hub, n1 = sim.step()
                for ev in det.evaluate(hub, n1, now_monotonic=float(idx * 5)):
                    store.record_event(ev, ts=f"2026-12-08T10:00:{idx:02d}+00:00")
                store.record_sample(hub, n1, ts=f"2026-12-08T10:00:{idx:02d}+00:00")

            hist = store.list_history(limit=20)
            self.assertEqual(len(hist), 5)
            self.assertIn("rain_pct", hist[0])

            stats = store.stats()
            self.assertGreater(stats["total"], 0)

            crit = store.list_events(severity="CRITICAL")
            self.assertTrue(all(r["severity"] == "CRITICAL" for r in crit))

            csv_text = store.export_csv()
            rows = list(csv.reader(io.StringIO(csv_text)))
            self.assertEqual(rows[0], ["id", "timestamp_utc", "device", "event_type", "severity", "status", "message"])
            self.assertEqual(len(rows) - 1, stats["total"])

            deleted = store.clear_events()
            self.assertEqual(deleted, stats["total"])
            self.assertEqual(store.stats()["total"], 0)

    def test_demo_simulator_manual_control(self) -> None:
        sim = DemoSimulator()
        sim.apply_control(pump=True)
        hub, n1 = sim.step()
        self.assertTrue(hub["relay_on"])
        self.assertEqual(hub["mode"], "MANUAL")
        self.assertTrue(n1["relay_on"])


if __name__ == "__main__":
    unittest.main()
