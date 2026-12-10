# TinyML Pipeline (`T04` & `T05`)

This directory implements **T05 (data collection, training & export tooling)** and generates the on-device classifier in [`firmware/hub_esp32s3/include/ai_model.h`](../firmware/hub_esp32s3/include/ai_model.h) that the hub runs in `AI` mode (**T04**).

The exported function keeps the contract used by `irrigation.cpp`, whatever inputs the model uses:
```cpp
inline bool ai_should_water(float tempC, float humidity, int soilPct, float lux, int rainPct, int minSoil);
```

## Deployment scenario: indoor bed / greenhouse

The AI decides whether to water an **indoor or greenhouse bed under a grow lamp**:

| Situation | Decision | Why |
|---|---|---|
| Soil dry, lamp off | Water | Normal irrigation |
| Soil near the threshold, **lamp on** | Wait | Watering under the lamp loses more to evaporation; water once the lamp is off |
| Soil very dry, lamp on | Water | The plant cannot wait |
| **Water level high** (rain / water-level sensor on the C3) | Do not water | Tray or bed already holds water |

In the lab the "grow lamp" is a phone flashlight held at a fixed distance from the BH1750 (~670 lx); normal room light is ~140 lx.

## 1. Environment setup
```powershell
cd tinyml
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
```

## 2. Before collecting
1. **Calibrate the soil sensor first** (`SOIL_DRY_RAW` / `SOIL_WET_RAW` in [`node_field_c3/include/config.h`](../firmware/node_field_c3/include/config.h)). Data recorded before calibration is on a different % scale. Current values: dry paper towel = **3108**, probe in water = **1276** (31-sample averages).
2. **PC on the same Wi-Fi as the hub.** Find the hub IP on LCD page 3 or in the hub boot log (`[WIFI] Connected! IP=...`).
3. **Check every input is live** at `http://<hub-ip>/`: soil and rain (C3 online), temperature/humidity (DHT22), **lux** (BH1750). A missing lux value is recorded as `0`, so do not collect without it.
4. **Switch the hub to `MANUAL`**, otherwise `AUTO` starts the pump whenever the probe is dry.

## 3. Collect labelled data (`collect_data.py`)
Each run appends `--samples` rows with one label to the CSV:
```powershell
python collect_data.py --source esp32 --url http://<hub-ip> --label <0|1> --samples 30 --interval 5 --out data/garden_dataset.csv
```

Record the dataset as **short blocks of 30 samples, alternating labels**, setting up the sensors before each block and waiting ~15 s for readings to settle:

| Block | Label | Soil probe | Water level | Light | Teaches |
|---|---|---|---|---|---|
| A | 1 | Dry paper towel (0 %) | Dry | Room | Dry → water |
| B | 0 | Probe in water (100 %) | Dry | Room | Wet → don't |
| C | 1 | Damp towel, 29–32 % | Dry | Room | Below threshold → water |
| D | 0 | Damp towel, 30–33 % | **Wet, 54–58 %** | Room | Water level high → don't |
| E | 1 | Damp towel, 36–38 % | Dry | Room | Just below threshold → water |
| F | 0 | Damp towel, 52–56 % | Dry | Room | Moist → don't |
| H | 0 | Damp towel, 46–50 % | Dry | Room | Just above threshold → don't |
| G | 0 | Damp towel, 36–37 % | Dry | **Lamp ~670 lx** | Near threshold + lamp → wait |
| G2 | 1 | Dry towel, 0–1 % | Dry | **Lamp ~670 lx** | Very dry + lamp → water |

Why this way:
- **Alternating blocks** stop the model from learning the time of day or room temperature instead of moisture.
- **`--interval 5`** (not 1.5 s): the C3 reports every 2 s and the DHT22 every 2.5 s, so faster polling just stores repeated rows.
- **Blocks near 40 %** (C, E, H, G) put the decision boundary where `min_soil` is; extremes alone would let the model place it anywhere between them.
- **G and G2 come as a pair**: with G alone the model could learn "lamp on → never water".
- Use the same towel throughout, adding drops to raise the reading, so the model learns moisture rather than material.
- **Watch the printed lines**: stop with `Ctrl+C` if a value is wrong for the block; rows already written stay in the file.

`data/*.csv` is git-ignored — copy the final dataset to `report/evidence/tinyml/` as evidence.

*Pipeline dry-run without hardware:* `python collect_data.py --source synthetic --samples 300 --out data/sample_dataset.csv`

## 4. Train & export (`train_export.py`)
```powershell
python train_export.py --input data/garden_dataset.csv --model mlp --features soil_margin,lux,rain_pct --output ../firmware/hub_esp32s3/include/ai_model.h --metrics-out ../report/evidence/tinyml/metrics.json
```

| Option | Meaning |
|---|---|
| `--model mlp` / `tree` | 1-hidden-layer ReLU network (8 units) or decision tree (`--max-depth`, default 4) |
| `--features` | Model inputs, any of `temperature,humidity,soil_margin,lux,rain_pct` (default all). `soil_margin = soil_pct - min_soil` |
| `--metrics-out` | JSON with accuracies, confusion matrix, features, sample counts |

The script prints test accuracy, 5-fold CV accuracy, **CV accuracy on unique rows** (repeated readings from a static setup can sit in both train and test folds and inflate accuracy — quote this one), the confusion matrix, and (for trees) the learned rules.

The exported network **clamps each input to the range seen in training** before using it, so it never extrapolates (e.g. a brighter lamp than any training sample is treated like the brightest one seen).

### Choices for the current model (dataset of 2026-12-10/11)
- **Inputs `soil_margin, lux, rain_pct` only.** Temperature (31.8–32.8 °C) and humidity (66–67 %) did not vary during collection, so they carried no real information; their small drift lined up with the recording order and produced spurious rules. Add them back with `--features` once a dataset covers different temperatures.
- **MLP, not tree.** The decision tree split on light at 668.5 lx — the few-lux gap between the two lamp blocks — and got 5 of 14 lamp sanity cases wrong. The MLP gets all of them right.

### Current model (`ai_model.h`)
MLP 3 → 8 → 1, 270 rows (82 unique): test 1.000, CV 1.000, **CV on unique rows 1.000**. Decision boundaries measured on the exported C++:

| Condition | Waters when |
|---|---|
| Lamp off (room light) | soil < **43 %** |
| Lamp on (≥ ~310 lx) | soil < **19 %** |
| Water level ≥ **18 %** | never |
| Very bright light (up to 100,000 lx), soil 0 % | still waters (clamped) |

## 5. Deploy and test on the hub
Rebuild and upload `firmware/hub_esp32s3` (or deploy via CoreIOT OTA), switch to **`AI`** mode and follow [TC-T04-01 in docs/TESTING.md](../docs/TESTING.md#tc-t04-01--ai-irrigation-decisions-on-the-hub). In `AI` mode the hub waters in 90 s bursts and waits 10 minutes after each run before deciding again.

## 6. Unit tests
```powershell
python -m unittest discover -s tests -v
```
Covers the collector, the C++ renderers, feature selection, unique-row CV, input clamping, and an end-to-end check that **compiles the exported `ai_model.h` with `g++` and runs it** (skipped if no host `g++`).

## 7. Evidence for the report (`report/evidence/tinyml/`)
- `garden_dataset.csv` — the dataset
- `collect_block_*.log` — collector output per block (blocks A and B were not logged; their rows are in the CSV)
- `train_mlp.log`, `metrics.json` — training output and metrics
- Photos of each block setup and a short clip of one block being recorded
