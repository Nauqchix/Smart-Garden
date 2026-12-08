# TinyML Pipeline (`T04` & `T05`)

This directory implements **T05 (Data collection, training & exporting tooling)** and generates the on-device C++ classifier deployed in [`firmware/hub_esp32s3/include/ai_model.h`](../firmware/hub_esp32s3/include/ai_model.h) for **T04**.

The exported function matches the exact contract used by `irrigation.cpp`:
```cpp
inline bool ai_should_water(float tempC, float humidity, int soilPct, float lux, int minSoil);
```

## 1. Environment Setup
```powershell
cd "D:\School Project\IOT\Assignment\tinyml"
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
```

## 2. Step 1 — Collect Real Sensor Data (Method 1)
Point `collect_data.py` at the `sg-hub` ESP32-S3 local Web Server IP (printed on the 3rd LCD page):

1. **Collect `should_water = 1` (Needs watering — ~150–200 samples)**:
   Keep the soil probe dry (below or near `min_soil`) under normal indoor/warm conditions:
   ```powershell
   python collect_data.py --source esp32 --url http://192.168.1.100 --label 1 --samples 150 --out data/garden_dataset.csv
   ```
2. **Collect `should_water = 0` (Do NOT water — ~150–200 samples)**:
   - Dip the soil probe in wet soil/water (~100 samples), AND
   - Shine a bright flashlight onto the BH1750 sensor (`lux > 30000`) while soil is near threshold (~50 samples):
   ```powershell
   python collect_data.py --source esp32 --url http://192.168.1.100 --label 0 --samples 150 --out data/garden_dataset.csv
   ```

*(Optional CoreIOT source)*: You can also poll CoreIOT directly with `--source coreiot --coreiot-user ... --coreiot-pass ... --device-id ...`.

*(Pipeline dry-run before hardware is connected)*:
```powershell
python collect_data.py --source synthetic --samples 300 --out data/sample_dataset.csv
```

## 3. Step 2 — Train & Export to ESP32-S3 (`ai_model.h`)
Train a compact Decision Tree (default, zero-overhead C++ `if/else`) or a 1-hidden-layer ReLU Neural Network (`--model mlp`):
```powershell
python train_export.py --input data/garden_dataset.csv --model tree --output ../firmware/hub_esp32s3/include/ai_model.h --metrics-out data/metrics.json
```
Save the printed **Test Accuracy**, **CV Accuracy**, **Confusion Matrix**, and **Classification Report** screenshots for Section 4 (*Measurement and Testing*) of the final report, then rebuild and flash `firmware/hub_esp32s3` (or deploy via CoreIOT OTA).

## 4. Unit Tests
```powershell
python -m unittest discover -s tests -v
```
