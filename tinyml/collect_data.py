"""Collect labeled Smart Garden telemetry into CSV for TinyML training (T05).

Matches the 5 real-hardware features:
- ``temperature`` (float, C)
- ``humidity`` (float, %)
- ``soil_pct`` (int, %)
- ``lux`` (float, lx from BH1750)
- ``rain_pct`` (int, %)
- ``min_soil`` (int, %)
- ``should_water`` (int, 0 or 1)
"""

from __future__ import annotations

import argparse
import csv
from datetime import datetime, timezone
import os
from pathlib import Path
import random
import time
from typing import Any

CSV_COLUMNS = [
    "timestamp_utc",
    "temperature",
    "humidity",
    "soil_pct",
    "lux",
    "rain_pct",
    "min_soil",
    "should_water",
]


def utc_now_iso() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def extract_esp32_sample(payload: dict[str, Any], label: int) -> dict[str, Any] | None:
    """Validate and normalize a JSON snapshot from ``sg-hub`` ``/api/status``."""
    if payload.get("dht_ok") is False:
        return None
    temp = payload.get("temperature")
    hum = payload.get("humidity")
    soil = payload.get("soil_pct")
    if temp is None or hum is None or soil is None:
        return None

    lux_val = payload.get("lux")
    rain_pct = payload.get("rain_pct", 0)
    min_soil = payload.get("min_soil", 40)
    return {
        "timestamp_utc": utc_now_iso(),
        "temperature": round(float(temp), 2),
        "humidity": round(float(hum), 2),
        "soil_pct": int(round(float(soil))),
        "lux": round(float(lux_val), 1) if lux_val is not None else 0.0,
        "rain_pct": int(round(float(rain_pct))) if rain_pct is not None else 0,
        "min_soil": int(round(float(min_soil))),
        "should_water": int(label),
    }


def append_rows_csv(out_path: str | Path, rows: list[dict[str, Any]]) -> Path:
    """Append telemetry rows to ``out_path``, creating header if file is new/empty."""
    path = Path(out_path)
    path.parent.mkdir(parents=True, exist_ok=True)
    write_header = not path.exists() or path.stat().st_size == 0
    with path.open("a", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=CSV_COLUMNS)
        if write_header:
            writer.writeheader()
        for row in rows:
            writer.writerow(row)
    return path


def generate_synthetic_rows(count: int = 300, seed: int = 42) -> list[dict[str, Any]]:
    """Generate a balanced synthetic dataset solely for offline pipeline smoke testing."""
    rng = random.Random(seed)
    rows: list[dict[str, Any]] = []
    half = count // 2
    for idx in range(count):
        want_water = 1 if idx < half else 0
        min_soil = rng.choice([35, 40, 45])
        if want_water == 1:
            if idx % 3 == 0:
                soil_pct = rng.randint(max(5, min_soil - 22), min_soil - 3)
                temp = rng.uniform(24.0, 35.0)
                hum = rng.uniform(42.0, 75.0)
                lux = rng.uniform(500.0, 24000.0)
                rain_pct = rng.randint(0, 15)
            else:
                soil_pct = rng.randint(min_soil - 2, min_soil + 4)
                temp = rng.uniform(32.5, 38.5)
                hum = rng.uniform(32.0, 50.0)
                lux = rng.uniform(1500.0, 26000.0)
                rain_pct = rng.randint(0, 10)
        else:
            mod = idx % 3
            if mod == 0:
                # Rain or wet surface: do NOT water
                soil_pct = rng.randint(max(15, min_soil - 12), min_soil + 25)
                temp = rng.uniform(23.0, 31.0)
                hum = rng.uniform(70.0, 95.0)
                lux = rng.uniform(300.0, 12000.0)
                rain_pct = rng.randint(50, 95)
            elif mod == 1:
                # Strong midday sun (>30000 lx): skip watering to avoid evaporation
                soil_pct = rng.randint(max(15, min_soil - 8), min_soil + 15)
                temp = rng.uniform(32.0, 40.0)
                hum = rng.uniform(35.0, 62.0)
                lux = rng.uniform(31000.0, 55000.0)
                rain_pct = rng.randint(0, 10)
            else:
                # Adequately moist soil
                soil_pct = rng.randint(min_soil + 6, 88)
                temp = rng.uniform(22.0, 34.0)
                hum = rng.uniform(52.0, 85.0)
                lux = rng.uniform(400.0, 25000.0)
                rain_pct = rng.randint(0, 20)

        rows.append(
            {
                "timestamp_utc": utc_now_iso(),
                "temperature": round(temp, 2),
                "humidity": round(hum, 2),
                "soil_pct": int(soil_pct),
                "lux": round(lux, 1),
                "rain_pct": int(rain_pct),
                "min_soil": int(min_soil),
                "should_water": want_water,
            }
        )
    rng.shuffle(rows)
    return rows


def collect_from_esp32(url: str, label: int, samples: int, interval: float, out_path: str | Path) -> int:
    import requests

    status_url = f"{url.rstrip('/')}/api/status"
    recorded = 0
    print(f"Polling {status_url} every {interval:.1f}s for {samples} samples (label={label})...")
    while recorded < samples:
        try:
            resp = requests.get(status_url, timeout=5)
            resp.raise_for_status()
            row = extract_esp32_sample(resp.json(), label)
            if row is None:
                print("[SKIP] DHT22 read error or missing sensor fields.")
            else:
                append_rows_csv(out_path, [row])
                recorded += 1
                print(
                    f"[{recorded}/{samples}] T={row['temperature']}C H={row['humidity']}% "
                    f"Soil={row['soil_pct']}% Lux={row['lux']}lx Rain={row['rain_pct']}% "
                    f"min={row['min_soil']}% -> label={label}"
                )
        except Exception as exc:
            print(f"[WARN] Poll failed: {exc}")
        if recorded < samples:
            time.sleep(interval)
    return recorded


def collect_from_coreiot(
    base_url: str,
    username: str,
    password: str,
    device_id: str,
    label: int,
    samples: int,
    interval: float,
    out_path: str | Path,
) -> int:
    import requests

    base = base_url.rstrip("/")
    auth = requests.post(
        f"{base}/api/auth/login",
        json={"username": username, "password": password},
        timeout=10,
    )
    auth.raise_for_status()
    headers = {"X-Authorization": f"Bearer {auth.json()['token']}"}

    recorded = 0
    print(f"Polling CoreIOT device {device_id} every {interval:.1f}s for {samples} samples (label={label})...")
    while recorded < samples:
        try:
            ts_resp = requests.get(
                f"{base}/api/plugins/telemetry/DEVICE/{device_id}/values/timeseries",
                params={"keys": "temperature,humidity,dht_ok,soil_pct,lux,rain_pct"},
                headers=headers,
                timeout=10,
            )
            ts_resp.raise_for_status()
            raw = ts_resp.json()

            attr_resp = requests.get(
                f"{base}/api/plugins/telemetry/DEVICE/{device_id}/values/attributes/SHARED_SCOPE",
                params={"keys": "min_soil"},
                headers=headers,
                timeout=10,
            )
            min_soil = 40
            if attr_resp.ok:
                for item in attr_resp.json():
                    if item.get("key") == "min_soil":
                        min_soil = int(item["value"])

            payload = {
                "temperature": raw.get("temperature", [{}])[0].get("value"),
                "humidity": raw.get("humidity", [{}])[0].get("value"),
                "dht_ok": str(raw.get("dht_ok", [{"value": "true"}])[0].get("value")).lower() != "false",
                "soil_pct": raw.get("soil_pct", [{}])[0].get("value"),
                "lux": raw.get("lux", [{}])[0].get("value"),
                "rain_pct": raw.get("rain_pct", [{}])[0].get("value"),
                "min_soil": min_soil,
            }
            row = extract_esp32_sample(payload, label)
            if row is None:
                print("[SKIP] Incomplete CoreIOT sample.")
            else:
                append_rows_csv(out_path, [row])
                recorded += 1
                print(
                    f"[{recorded}/{samples}] T={row['temperature']}C H={row['humidity']}% "
                    f"Soil={row['soil_pct']}% Lux={row['lux']}lx Rain={row['rain_pct']}% -> label={label}"
                )
        except Exception as exc:
            print(f"[WARN] CoreIOT poll failed: {exc}")
        if recorded < samples:
            time.sleep(interval)
    return recorded


def main() -> None:
    try:
        from dotenv import load_dotenv

        load_dotenv()
    except ImportError:
        pass

    parser = argparse.ArgumentParser(description="Collect labeled Smart Garden samples into CSV (T05).")
    parser.add_argument("--source", choices=("esp32", "coreiot", "synthetic"), default="esp32")
    parser.add_argument("--url", default="http://192.168.1.100", help="ESP32-S3 hub URL (for --source esp32)")
    parser.add_argument("--label", type=int, choices=(0, 1), default=1, help="0=No water, 1=Should water")
    parser.add_argument("--samples", type=int, default=100, help="Number of samples to collect")
    parser.add_argument("--interval", type=float, default=1.5, help="Polling interval in seconds")
    parser.add_argument("--out", default="data/garden_dataset.csv", help="Output CSV path")
    parser.add_argument("--coreiot-url", default=os.getenv("COREIOT_BASE_URL", "https://app.coreiot.io"))
    parser.add_argument("--coreiot-user", default=os.getenv("COREIOT_USERNAME", ""))
    parser.add_argument("--coreiot-pass", default=os.getenv("COREIOT_PASSWORD", ""))
    parser.add_argument("--device-id", default=os.getenv("COREIOT_HUB_DEVICE_ID", ""))
    args = parser.parse_args()

    if args.source == "synthetic":
        out = Path(args.out)
        if out.exists():
            out.unlink()
        rows = generate_synthetic_rows(count=args.samples)
        append_rows_csv(out, rows)
        print(f"Generated {len(rows)} synthetic smoke-test rows at {out}")
        return

    if args.source == "coreiot":
        if not (args.coreiot_user and args.coreiot_pass and args.device_id):
            raise SystemExit("CoreIOT mode requires --coreiot-user, --coreiot-pass, and --device-id (or .env).")
        collect_from_coreiot(
            args.coreiot_url,
            args.coreiot_user,
            args.coreiot_pass,
            args.device_id,
            args.label,
            args.samples,
            args.interval,
            args.out,
        )
        return

    collect_from_esp32(args.url, args.label, args.samples, args.interval, args.out)


if __name__ == "__main__":
    main()
