# TinyML Pipeline (`T04` & `T05`)

This directory implements **T05 (Data collection, training & exporting tooling)** and generates the on-device C++ classifier deployed in [`firmware/hub_esp32s3/include/ai_model.h`](../firmware/hub_esp32s3/include/ai_model.h) for **T04**.

The exported function matches the exact contract used by `irrigation.cpp`:
```cpp
inline bool ai_should_water(float tempC, float humidity, int soilPct, float lux, int rainPct, int minSoil);
```

## 1. Environment Setup
```powershell
cd "D:\School Project\IOT\Assignment\tinyml"
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
```

## 2. Step 1 — Collect Real Sensor Data
Point `collect_data.py` at your ESP32-S3 hub IP (shown on LCD page 3) once both the ESP32-S3 and ESP32-C3 are running:

1. **Collect `should_water = 1` (Needs watering — ~150 samples)**:
   Keep the soil probe dry under normal indoor/warm light and dry rain sensor:
   ```powershell
   python collect_data.py --source esp32 --url http://192.168.1.100 --label 1 --samples 150 --out data/garden_dataset.csv
   ```
2. **Collect `should_water = 0` (Do NOT water — ~150 samples)**:
   - Dip the soil probe in wet soil/water (~75 samples),
   - Drop water on the rain sensor (~40 samples), AND
   - Shine a bright flashlight onto the BH1750 sensor (`lux > 30000`) while soil is near threshold (~35 samples):
   ```powershell
   python collect_data.py --source esp32 --url http://192.168.1.100 --label 0 --samples 150 --out data/garden_dataset.csv
   ```

*(Pipeline dry-run before hardware is connected)*:
```powershell
python collect_data.py --source synthetic --samples 300 --out data/sample_dataset.csv
```

## 3. Step 2 — Train & Export to ESP32-S3 (`ai_model.h`)
```powershell
python train_export.py --input data/garden_dataset.csv --model tree --output ../firmware/hub_esp32s3/include/ai_model.h --metrics-out data/metrics.json
```
Save screenshots of the printed **Test Accuracy**, **CV Accuracy**, and **Confusion Matrix** for Section 4 of the final report, then rebuild and upload `firmware/hub_esp32s3` (or deploy via CoreIOT OTA).

## 4. Unit Tests
```powershell
python -m unittest discover -s tests -v
```
