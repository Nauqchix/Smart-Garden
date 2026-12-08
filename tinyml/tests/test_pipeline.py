"""Unit tests for TinyML data collection and C++ header export pipeline (T04/T05)."""

import csv
import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from collect_data import (  # noqa: E402
    CSV_COLUMNS,
    append_rows_csv,
    extract_esp32_sample,
    generate_synthetic_rows,
)
from train_export import render_mlp_header, render_tree_header, train_and_export  # noqa: E402


class TestTinyMLCollector(unittest.TestCase):
    def test_extract_esp32_sample_valid_and_fallbacks(self) -> None:
        payload = {
            "temperature": 31.4,
            "humidity": 62,
            "dht_ok": True,
            "soil_pct": 37,
            "lux": 14500.5,
            "rain_pct": 5,
        }
        row = extract_esp32_sample(payload, label=1)
        self.assertIsNotNone(row)
        self.assertEqual(row["temperature"], 31.4)
        self.assertEqual(row["humidity"], 62.0)
        self.assertEqual(row["soil_pct"], 37)
        self.assertEqual(row["lux"], 14500.5)
        self.assertEqual(row["rain_pct"], 5)
        self.assertEqual(row["min_soil"], 40)
        self.assertEqual(row["should_water"], 1)

    def test_extract_esp32_sample_rejects_dht_error_or_missing_fields(self) -> None:
        self.assertIsNone(extract_esp32_sample({"dht_ok": False, "temperature": 30, "humidity": 60, "soil_pct": 40}, 0))
        self.assertIsNone(extract_esp32_sample({"dht_ok": True, "soil_pct": 40}, 0))

    def test_append_rows_csv_and_synthetic_balance(self) -> None:
        rows = generate_synthetic_rows(count=40, seed=7)
        self.assertEqual(len(rows), 40)
        self.assertEqual(sum(r["should_water"] for r in rows), 20)

        with tempfile.TemporaryDirectory() as tmp:
            csv_path = Path(tmp) / "garden.csv"
            append_rows_csv(csv_path, rows[:10])
            append_rows_csv(csv_path, rows[10:])
            with csv_path.open("r", encoding="utf-8") as fh:
                parsed = list(csv.reader(fh))
            self.assertEqual(parsed[0], CSV_COLUMNS)
            self.assertEqual(len(parsed), 41)


class TestTinyMLExporter(unittest.TestCase):
    def test_render_tree_and_mlp_headers_match_contract(self) -> None:
        medians = {"temperature": 30.0, "humidity": 60.0, "lux": 12000.0}
        nodes = [
            {"leaf": False, "feature": 2, "threshold": -2.5, "left": 1, "right": 2},
            {"leaf": True, "pred": 1},
            {"leaf": True, "pred": 0},
        ]
        tree_cpp = render_tree_header(nodes, sample_count=100, test_acc=0.95, cv_acc=0.94, medians=medians)
        self.assertIn(
            "inline bool ai_should_water(float tempC, float humidity, int soilPct, float lux, int rainPct,",
            tree_cpp,
        )
        self.assertIn("isfinite(tempC)", tree_cpp)
        self.assertIn("soilMargin <= -2.5000f", tree_cpp)

        mlp_cpp = render_mlp_header(
            means=[30.0, 60.0, 0.0, 12000.0, 10.0],
            scales=[3.0, 10.0, 15.0, 8000.0, 20.0],
            w1=[[0.1, -0.2], [0.3, 0.4], [-0.5, 0.6], [0.7, -0.8], [0.2, -0.3]],
            b1=[0.1, -0.1],
            w2=[0.5, -0.4],
            b2=0.05,
            sample_count=100,
            test_acc=0.93,
            cv_acc=0.92,
            medians=medians,
        )
        self.assertIn(
            "inline bool ai_should_water(float tempC, float humidity, int soilPct, float lux, int rainPct,",
            mlp_cpp,
        )
        self.assertIn("W1[5][2]", mlp_cpp)

    @unittest.skipUnless(
        importlib.util.find_spec("pandas") and importlib.util.find_spec("sklearn"),
        "pandas/scikit-learn not installed in active interpreter",
    )
    def test_end_to_end_train_and_export(self) -> None:
        rows = generate_synthetic_rows(count=120, seed=99)
        with tempfile.TemporaryDirectory() as tmp:
            csv_path = Path(tmp) / "train.csv"
            out_h = Path(tmp) / "ai_model.h"
            metrics_json = Path(tmp) / "metrics.json"
            append_rows_csv(csv_path, rows)
            metrics = train_and_export(csv_path, out_h, model_type="tree", metrics_out=metrics_json)
            self.assertGreaterEqual(metrics["test_accuracy"], 0.8)
            self.assertTrue(out_h.exists())
            self.assertTrue(metrics_json.exists())


if __name__ == "__main__":
    unittest.main()
