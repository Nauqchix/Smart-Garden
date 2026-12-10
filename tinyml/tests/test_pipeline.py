"""Unit tests for TinyML data collection and C++ header export pipeline (T04/T05)."""

import csv
import importlib.util
from pathlib import Path
import random
import shutil
import subprocess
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

    def test_mlp_header_uses_only_selected_features(self) -> None:
        medians = {"temperature": 30.0, "humidity": 60.0, "lux": 140.0}
        cpp = render_mlp_header(
            means=[0.0, 300.0, 10.0],
            scales=[30.0, 250.0, 20.0],
            w1=[[0.1, -0.2], [0.3, 0.4], [-0.5, 0.6]],
            b1=[0.1, -0.1],
            w2=[0.5, -0.4],
            b2=0.05,
            sample_count=100,
            test_acc=1.0,
            cv_acc=1.0,
            medians=medians,
            features=["soil_margin", "lux", "rain_pct"],
        )
        self.assertIn("const float raw[3] = {soilMargin, luxVal, rainVal};", cpp)
        self.assertIn("W1[3][2]", cpp)
        self.assertNotIn("const float temp =", cpp)
        self.assertNotIn("const float hum =", cpp)
        # signature stays the same so the firmware call site does not change
        self.assertIn("inline bool ai_should_water(float tempC, float humidity, int soilPct, float lux, int rainPct,", cpp)

    @unittest.skipUnless(shutil.which("g++"), "needs a host g++")
    def test_mlp_header_clamps_inputs_to_training_range(self) -> None:
        # hand-made net: out = (1000 - lux) - 100 -> water while lux <= 900.
        # Unclamped, lux = 20000 would say "don't water"; clamped to the training max
        # (800 lx) it must decide as at 800 lx -> water.
        cpp = render_mlp_header(
            means=[0.0, 0.0, 0.0], scales=[1.0, 1.0, 1.0],
            w1=[[0.0], [-1.0], [0.0]], b1=[1000.0], w2=[1.0], b2=-100.0,
            sample_count=10, test_acc=1.0, cv_acc=1.0,
            medians={"temperature": 30.0, "humidity": 60.0, "lux": 140.0},
            features=["soil_margin", "lux", "rain_pct"],
            input_min=[-40.0, 100.0, 0.0], input_max=[60.0, 800.0, 60.0],
        )
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "ai_model.h").write_text(cpp, encoding="utf-8")
            (tmp / "main.cpp").write_text(
                '#include <stdio.h>\n#include "ai_model.h"\n'
                'int main(){ printf("%d%d", ai_should_water(30.0f, 60.0f, 10, 500.0f, 0, 40),'
                ' ai_should_water(30.0f, 60.0f, 10, 20000.0f, 0, 40)); return 0; }\n',
                encoding="utf-8",
            )
            exe = tmp / "probe.exe"
            build = subprocess.run(["g++", "-std=c++17", "-Wall", "-Werror", "-o", str(exe), str(tmp / "main.cpp")],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            self.assertEqual(subprocess.run([str(exe)], capture_output=True, text=True).stdout, "11")

    def test_tree_header_maps_feature_index_to_selected_features(self) -> None:
        medians = {"temperature": 30.0, "humidity": 60.0, "lux": 140.0}
        nodes = [
            {"leaf": False, "feature": 1, "threshold": 400.0, "left": 1, "right": 2},
            {"leaf": True, "pred": 1},
            {"leaf": True, "pred": 0},
        ]
        cpp = render_tree_header(nodes, sample_count=10, test_acc=1.0, cv_acc=1.0, medians=medians,
                                 features=["soil_margin", "lux", "rain_pct"])
        self.assertIn("luxVal <= 400.0000f", cpp)
        self.assertNotIn("const float temp =", cpp)

    @unittest.skipUnless(
        importlib.util.find_spec("pandas") and importlib.util.find_spec("sklearn"),
        "pandas/scikit-learn not installed in active interpreter",
    )
    def test_train_with_feature_subset_reports_unique_row_cv(self) -> None:
        rows = generate_synthetic_rows(count=120, seed=5)
        with tempfile.TemporaryDirectory() as tmp:
            csv_path = Path(tmp) / "train.csv"
            append_rows_csv(csv_path, rows + rows[:30])  # 30 exact duplicates
            metrics = train_and_export(csv_path, Path(tmp) / "ai_model.h", model_type="mlp",
                                       features=["soil_margin", "lux", "rain_pct"])
            self.assertEqual(metrics["features"], ["soil_margin", "lux", "rain_pct"])
            self.assertEqual(metrics["samples"], 150)
            self.assertEqual(metrics["unique_samples"], 120)
            self.assertIn("cv_accuracy_unique", metrics)

    @unittest.skipUnless(
        importlib.util.find_spec("pandas") and importlib.util.find_spec("sklearn") and shutil.which("g++"),
        "needs pandas, scikit-learn and a host g++",
    )
    def test_exported_mlp_cpp_compiles_and_decides_like_training_data(self) -> None:
        # clear rule: water when soil < 30 % unless water level >= 60 %; lux is noise
        rng = random.Random(1)
        rows = []
        for _ in range(240):
            soil = rng.choice([rng.randint(0, 20), rng.randint(60, 100)])
            rain = rng.choice([0, rng.randint(70, 100)])
            rows.append({"timestamp_utc": "t", "temperature": 30.0, "humidity": 60.0, "soil_pct": soil,
                         "lux": float(rng.randint(100, 800)), "rain_pct": rain, "min_soil": 40,
                         "should_water": int(soil < 30 and rain < 60)})
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            append_rows_csv(tmp / "train.csv", rows)
            train_and_export(tmp / "train.csv", tmp / "ai_model.h", model_type="mlp",
                             features=["soil_margin", "lux", "rain_pct"])
            (tmp / "main.cpp").write_text(
                '#include <stdio.h>\n#include "ai_model.h"\n'
                "int main(){\n"
                '  printf("%d", ai_should_water(30.0f, 60.0f, 10, 400.0f, 0, 40));\n'   # dry, no water level -> 1
                '  printf("%d", ai_should_water(30.0f, 60.0f, 10, 400.0f, 90, 40));\n'  # dry but flooded -> 0
                '  printf("%d", ai_should_water(30.0f, 60.0f, 85, 400.0f, 0, 40));\n'   # wet -> 0
                '  printf("%d", ai_should_water(NAN, NAN, 10, NAN, 0, 40));\n'          # sensors missing -> still 1
                "  return 0;\n}\n",
                encoding="utf-8",
            )
            exe = tmp / "probe.exe"
            build = subprocess.run(["g++", "-std=c++17", "-Wall", "-Werror", "-o", str(exe), str(tmp / "main.cpp")],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
            self.assertEqual(out, "1001")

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
