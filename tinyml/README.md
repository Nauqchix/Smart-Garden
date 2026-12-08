# TinyML Pipeline (`T04` & `T05`)

This directory implements **T05 (Data collection, training & exporting tooling)** and generates the C++ classifier header deployed on the ESP32-S3 for **T04**.

## Environment Setup
```powershell
cd "D:\School Project\IOT\Assignment\tinyml"
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
```

## Step 1: Collect Labeled Sensor Data (`collect_data.py`)
The ESP32-S3 prints Serial lines formatted as `DATA,temp_c,air_hum,soil_pct,light_pct,rain_pct,ai_state`.
Run the collector for each scenario (`NORMAL`, `NEED_WATER`, `FLOOD_RISK`, `HEAT_STRESS`):
```powershell
python collect_data.py --port COM5 --label NEED_WATER --samples 100 --out data/garden_dataset.csv
```

## Step 2: Train & Export C++ Model (`train_export.py`)
```powershell
python train_export.py --input data/garden_dataset.csv --output ../firmware/hub_esp32s3/include/tinyml_model.h
```
The script prints test accuracy and a classification report (save screenshots for Section 4 of the report) and writes `predict_garden_state(...)` into the ESP32-S3 firmware header.
