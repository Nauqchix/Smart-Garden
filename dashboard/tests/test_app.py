"""Tests for the poller wiring in app.py (hub offline detection)."""

from pathlib import Path
import sys
import tempfile
import time
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import app  # noqa: E402
from event_engine import EventDetector, EventStore  # noqa: E402


class TestHubOfflineWiring(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.store = EventStore(Path(self._tmp.name) / "events.db")
        patches = [
            mock.patch.object(app, "store", self.store),
            mock.patch.object(app, "detector", EventDetector(hub_offline_after_s=0)),
        ]
        for p in patches:
            p.start()
            self.addCleanup(p.stop)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def test_poll_failure_records_hub_offline_event(self) -> None:
        app.handle_poll_failure(RuntimeError("connection refused"), now_monotonic=0.0)

        events = self.store.list_events()
        self.assertEqual([(e["event_type"], e["status"]) for e in events], [("HUB_OFFLINE", "RAISED")])
        with app._state_lock:
            self.assertIn("HUB_OFFLINE", [a["alarm_type"] for a in app._live_state["active_alarms"]])
            self.assertEqual(app._live_state["meta"]["error"], "connection refused")

    def test_hub_offline_message_uses_short_reason(self) -> None:
        import requests
        long_err = requests.ConnectionError(
            "HTTPConnectionPool(host='192.168.1.100', port=80): Max retries exceeded with url: /api/status "
            "(Caused by NewConnectionError('Failed to establish a new connection: [WinError 10061]'))"
        )
        app.handle_poll_failure(long_err, now_monotonic=0.0)
        event = self.store.list_events()[0]
        self.assertTrue(event["message"].endswith(": connection failed"), event["message"])
        with app._state_lock:  # header keeps the full detail for debugging
            self.assertIn("Max retries exceeded", app._live_state["meta"]["error"])

    def test_hub_offline_message_for_timeout(self) -> None:
        import requests
        app.handle_poll_failure(requests.Timeout("Read timed out. (read timeout=5)"), now_monotonic=0.0)
        self.assertTrue(self.store.list_events()[0]["message"].endswith(": timeout"))

    def test_esp32_missing_field_node_values_stay_missing(self) -> None:
        # hub firmware omits soil/rain while the C3 is offline -> must not become 0 %
        status = {"node1_online": False, "relay_on": False, "temperature": 27.0, "dht_ok": True,
                  "mode": "AUTO", "garden_state": "NODE_OFFLINE", "min_soil": 40}
        resp = mock.Mock()
        resp.json.return_value = status
        with mock.patch.object(app, "DATA_SOURCE", "esp32"), \
                mock.patch.object(app.requests, "get", return_value=resp):
            hub, node1 = app.fetch_snapshot()
        self.assertIsNone(node1["soil_pct"])
        self.assertIsNone(node1["soil_raw"])
        self.assertIsNone(node1["rain_pct"])

    def test_flood_alarm_not_cleared_while_field_node_offline(self) -> None:
        detector = EventDetector()
        detector.evaluate({"rain_pct": 80}, {"rain_pct": 80}, now_monotonic=0.0)
        offline_hub = {"node1_online": False}
        offline_n1 = {"online": False, "soil_pct": None, "rain_pct": None}
        events = detector.evaluate(offline_hub, offline_n1, now_monotonic=5.0)
        self.assertNotIn("FLOOD_RISK_CLEARED", [e.event_type for e in events])

    def test_coreiot_stale_telemetry_counts_as_failure(self) -> None:
        old_ms = (time.time() - 120) * 1000
        fake = mock.Mock()
        fake.fetch_timeseries.return_value = {"soil_pct": (55, old_ms), "mode": ("AUTO", old_ms)}
        fake.fetch_shared_attributes.return_value = {}
        with mock.patch.object(app, "DATA_SOURCE", "coreiot"), \
                mock.patch.object(app, "COREIOT_HUB_DEVICE_ID", "hub-id"), \
                mock.patch.object(app, "coreiot_client", fake):
            with self.assertRaisesRegex(RuntimeError, "no telemetry from sg-hub"):
                app.fetch_snapshot()

    def test_coreiot_fresh_telemetry_is_accepted(self) -> None:
        now_ms = time.time() * 1000
        fake = mock.Mock()
        fake.fetch_timeseries.return_value = {"soil_pct": (55, now_ms), "mode": ("AUTO", now_ms)}
        fake.fetch_shared_attributes.return_value = {}
        with mock.patch.object(app, "DATA_SOURCE", "coreiot"), \
                mock.patch.object(app, "COREIOT_HUB_DEVICE_ID", "hub-id"), \
                mock.patch.object(app, "COREIOT_FIELD_DEVICE_ID", ""), \
                mock.patch.object(app, "coreiot_client", fake):
            hub, _ = app.fetch_snapshot()
        self.assertEqual(hub["soil_pct"], 55)


if __name__ == "__main__":
    unittest.main()
