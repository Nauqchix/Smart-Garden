"""Collect labeled sensor telemetry from ESP32-S3 Serial into a CSV dataset (T05)."""

import argparse
import csv
from pathlib import Path
import serial

VALID_LABELS = ("NORMAL", "NEED_WATER", "FLOOD_RISK", "HEAT_STRESS")


def main() -> None:
    parser = argparse.ArgumentParser(description="Collect labeled Smart Garden samples via Serial.")
    parser.add_argument("--port", required=True, help="Serial port of ESP32-S3 (e.g. COM5)")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200)")
    parser.add_argument("--label", required=True, choices=VALID_LABELS, help="Ground-truth class label")
    parser.add_argument("--samples", type=int, default=100, help="Number of samples to record")
    parser.add_argument("--out", default="data/garden_dataset.csv", help="Output CSV path")
    args = parser.parse_args()

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    write_header = not out_path.exists() or out_path.stat().st_size == 0

    recorded = 0
    with serial.Serial(args.port, args.baud, timeout=2) as ser, out_path.open("a", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        if write_header:
            writer.writerow(["temp_c", "air_hum", "soil_pct", "light_pct", "rain_pct", "label"])

        print(f"Listening on {args.port} for {args.samples} '{args.label}' samples...")
        while recorded < args.samples:
            line = ser.readline().decode("utf-8", errors="ignore").strip()
            if not line.startswith("DATA,"):
                continue
            parts = line.split(",")
            if len(parts) < 6:
                continue
            row = [parts[1], parts[2], parts[3], parts[4], parts[5], args.label]
            writer.writerow(row)
            f.flush()
            recorded += 1
            print(f"[{recorded}/{args.samples}] {row}")

    print(f"Saved {recorded} samples to {out_path}")


if __name__ == "__main__":
    main()
