# Final Report & Submission Deliverables

Required LMS report filename (per `Project_Annoucement_IoT.pdf`):
`[ClassCode]_[GroupCode]_IoTReport.pdf`

## 6 Required Report Sections
1. **Introduction**: Problem statement, clear system feature proposal, and at least **5 academic/technical references**.
2. **System Analysis**: Functional decomposition, feature layering (Sensors, Communication, AI, CoreIOT), and mapping to Technology Element codes (`Txx / Nxx`).
3. **System Implementation**: Detailed hardware wiring, ESP32-C3 & ESP32-S3 firmware, CoreIOT setup, TinyML pipeline, local Web Server, and Custom Event Dashboard (`N06`) with screenshots.
4. **Measurement and Testing**: Test scenarios, quantitative measurement data (ESP-NOW latency, TinyML accuracy, OTA transfer time), and evaluation.
5. **Conclusion and Future Work**: Summary of achieved results, limitations, and future improvements.
6. **Source Code User Guide**: Step-by-step instructions to install, configure, and run the source code from GitHub.

---

## Technology Element Self-Assessment Table Template

| Code | Element | Max Points | Self-Assessed | Evidence Location (Report / Video / GitHub) |
|---|---|---:|---:|---|
| T04 | On-device TinyML inference on ESP32-S3 | 1.0 | | `firmware/hub_esp32s3/include/tinyml_model.h` + Video |
| T05 | Tooling for data collection, training & export | 1.0 | | `tinyml/collect_data.py`, `tinyml/train_export.py` |
| T06 | Bidirectional ESP-NOW communication | 1.5 | | `firmware/common/protocol.h` + Serial logs |
| T07 | Self-implemented on-device Web Server | 1.0 | | Browser UI screenshot + Relay actuation video |
| T11 | CoreIOT Dashboard monitoring & control | 1.0 | | `coreiot/dashboards/` + Dashboard screenshot |
| T12 | CoreIOT RuleChain smart automation | 1.0 | | `coreiot/rulechains/` + RuleChain screenshot |
| T13 | Threshold alert notifications | 0.5 | | CoreIOT Alarm / Notification screenshot |
| T14 | OTA firmware updates via CoreIOT | 2.0 | | LCD `v1.0.0 -> v1.1.0` video + `UPDATED` screenshot |
| N06 | *(Bonus)* Custom Event Detection & Recording Dashboard | 1.0 | | `dashboard/app.py` + UI screenshot + CSV log |

---

## Task Assignment Table Template

| Member | Student ID | Primary Responsibilities | Contribution (%) |
|---|---|---|---:|
| Member 1 | | ESP32-C3 firmware, hardware wiring, sensor calibration | |
| Member 2 | | ESP32-S3 firmware, LCD, local Web Server, CoreIOT & OTA | |
| Member 3 | | TinyML pipeline, Custom Event Dashboard (`N06`), benchmarking, Report & Demo Video | |
