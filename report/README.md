# Final Report & Submission Deliverables

Required LMS report filename (per `Project_Annoucement_IoT.pdf`):
`[ClassCode]_[GroupCode]_IoTReport.pdf`

## 6 Required Report Sections
1. **Introduction**: Problem statement, clear system feature proposal, and at least **5 academic/technical references**.
2. **System Analysis**: Functional decomposition, feature layering (Sensors, Communication, AI, CoreIOT), and mapping to Technology Element codes (`Txx / Nxx`).
3. **System Implementation**: Hardware wiring, ESP32-S3 hub firmware (`sg-hub`), Tasmota field node (`sg-field-node`), CoreIOT setup, TinyML pipeline, local Web Server, and Custom Event Dashboard (`N06`) with screenshots.
4. **Measurement and Testing**: Test scenarios, quantitative measurement data (sensor calibration, TinyML test/CV accuracy & confusion matrix, OTA update duration, event detection latency), and evaluation.
5. **Conclusion and Future Work**: Summary of achieved results, limitations, and future improvements.
6. **Source Code User Guide**: Step-by-step instructions to install, configure, and run the source code from GitHub.

---

## Technology Element Self-Assessment Table Template

| Code | Element | Max Points | Self-Assessed | Evidence Location (Report / Video / GitHub) |
|---|---|---:|---:|---|
| T01 | Sensor using the I2C interface on Tasmota (`INA219`) | 0.5 | | `firmware/hub_esp32s3/src/node1_tasmota.cpp` + Tasmota & CoreIOT screenshots |
| T04 | On-device TinyML inference (`ai_should_water`) | 1.0 | | `firmware/hub_esp32s3/include/ai_model.h` + Serial/Dashboard demo |
| T05 | Tooling for data collection, training & export | 1.0 | | `tinyml/collect_data.py`, `tinyml/train_export.py` + Accuracy/CM screenshot |
| T07 | Self-implemented on-device Web Server | 1.0 | | `firmware/hub_esp32s3/src/web_local.cpp` + Browser screenshot & Video |
| T11 | CoreIOT Dashboard monitoring & control | 1.0 | | `coreiot/dashboards/smart_garden.json` + Dashboard screenshot |
| T12 | CoreIOT RuleChain smart automation | 1.0 | | `coreiot/rulechains/` + RuleChain screenshot & debug log |
| T13 | Threshold alert notifications | 0.5 | | `coreiot/DEVICE_CONTRACT.md` + CoreIOT Alarm screenshot |
| T14 | OTA firmware updates via CoreIOT | 2.0 | | `firmware/hub_esp32s3/src/ota.cpp` + LCD `v2.0.0 -> v2.0.1` & `UPDATED` log |
| N06 | *(Bonus)* Custom Event Detection & Recording Dashboard | 1.0 | | `dashboard/app.py`, `dashboard/event_engine.py` + UI screenshot & CSV log |

---

## Task Assignment Table Template

| Member | Student ID | Primary Responsibilities | Contribution (%) |
|---|---|---|---:|
| Member 1 | | ESP32-S3 hub firmware, Tasmota Node 1, CoreIOT contract, Dashboard & OTA | |
| Member 2 | | Custom Event Dashboard (`N06`), TinyML pipeline (`T04/T05`), RuleChain, Testing & Report | |
