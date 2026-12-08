"""Unit tests for Smart Garden event detection, persistence, and demo simulator (N06)."""

import csv
import io
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from event_engine import DemoSimulator, EventDetector, EventStore  # noqa: E402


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
            "relay_on": False,
            "mode": "AUTO",
            "pump_trigger": "NONE",
            "garden_state": "NORMAL",
            "node1_online": True,
        }
        self.base_n1 = {
            "online": True,
            "temperature": 29.5,
            "humidity": 66,
            "voltage": 5.02,
            "current": 0.05,
            "power": 0.25,
            "relay_on": False,
        }

    def test_dry_soil_uses_dynamic_min_soil(self) -> None:
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=1.0)
        dry = {**self.base_hub, "soil_pct": 38, "min_soil": 40}
        evs = self.det.evaluate(dry, self.base_n1, now_monotonic=2.0)
        self.assertEqual([e.event_type for e in evs], ["DRY_SOIL"])
        self.assertEqual(evs[0].severity, "CRITICAL")
        self.assertEqual(len(self.det.active_alarms), 1)

        recovered = {**self.base_hub, "soil_pct": 42, "min_soil": 40}
        evs2 = self.det.evaluate(recovered, self.base_n1, now_monotonic=3.0)
        self.assertEqual([e.event_type for e in evs2], ["DRY_SOIL_CLEARED"])
        self.assertEqual(len(self.det.active_alarms), 0)

    def test_heat_stress_hysteresis_both_devices(self) -> None:
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=1.0)
        hot_hub = {**self.base_hub, "temperature": 38.5}
        hot_n1 = {**self.base_n1, "temperature": 39.0}
        evs = self.det.evaluate(hot_hub, hot_n1, now_monotonic=2.0)
        self.assertEqual([(e.device, e.event_type) for e in evs], [
            ("sg-hub", "HEAT_STRESS"),
            ("sg-field-node", "HEAT_STRESS"),
        ])

        # 36.0 C stays inside hysteresis band (should NOT clear)
        mid_hub = {**self.base_hub, "temperature": 36.0}
        mid_n1 = {**self.base_n1, "temperature": 36.0}
        evs_mid = self.det.evaluate(mid_hub, mid_n1, now_monotonic=3.0)
        self.assertEqual(evs_mid, [])
        self.assertEqual(len(self.det.active_alarms), 2)

        # Below 35.0 C clears both alarms
        cool_hub = {**self.base_hub, "temperature": 34.5}
        cool_n1 = {**self.base_n1, "temperature": 34.0}
        evs_cool = self.det.evaluate(cool_hub, cool_n1, now_monotonic=4.0)
        self.assertEqual([e.event_type for e in evs_cool], ["HEAT_STRESS_CLEARED", "HEAT_STRESS_CLEARED"])
        self.assertEqual(len(self.det.active_alarms), 0)

    def test_over_current_and_node1_relay_and_offline(self) -> None:
        self.det.evaluate(self.base_hub, self.base_n1, now_monotonic=1.0)
        high_curr = {**self.base_n1, "current": 1.15, "relay_on": True}
        off_hub = {**self.base_hub, "node1_online": False, "dht_ok": False}
        evs = self.det.evaluate(off_hub, high_curr, now_monotonic=2.0)
        types = {(e.device, e.event_type) for e in evs}
        self.assertEqual(types, {
            ("sg-hub", "DHT_ERROR"),
            ("sg-hub", "NODE1_OFFLINE"),
            ("sg-field-node", "OVER_CURRENT"),
            ("sg-field-node", "NODE1_RELAY_CHANGED"),
        })

        # 0.9 A stays active; <0.8 A clears
        still_high = {**high_curr, "current": 0.9}
        self.assertEqual(self.det.evaluate(off_hub, still_high, now_monotonic=3.0), [])
        ok_n1 = {**high_curr, "current": 0.7}
        evs_ok = self.det.evaluate(self.base_hub, ok_n1, now_monotonic=4.0)
        self.assertEqual({e.event_type for e in evs_ok}, {
            "DHT_ERROR_CLEARED",
            "NODE1_OFFLINE_CLEARED",
            "OVER_CURRENT_CLEARED",
        })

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

            # History must be pruned to max_history=5
            hist = store.list_history(limit=20)
            self.assertEqual(len(hist), 5)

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
        sim.apply_control(pump=True, node1_relay=True)
        hub, n1 = sim.step()
        self.assertTrue(hub["relay_on"])
        self.assertEqual(hub["mode"], "MANUAL")
        self.assertTrue(n1["relay_on"])


if __name__ == "__main__":
    unittest.main()
