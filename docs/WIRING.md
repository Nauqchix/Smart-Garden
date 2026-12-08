# Hardware Wiring & Bring-up Guide

> [!IMPORTANT]
> 1. Always **disconnect USB power** before plugging or unplugging jumper wires.
> 2. On the ESP32-S3 DevKitC-1, **plug your USB cable into the `UART` port** (NOT the `USB` OTG port) for flashing and Serial Monitor output, because `GPIO20` drives the Alert LED and `ARDUINO_USB_CDC_ON_BOOT=0` is set in `platformio.ini`.

---

## 1. Node 2 — Central Hub (`ESP32-S3 DevKitC-1`, `sg-hub`)

Pin assignments match [`firmware/hub_esp32s3/include/config.h`](../firmware/hub_esp32s3/include/config.h). These pins avoid strapping pins (`GPIO0`, `GPIO45`, `GPIO46`), flash (`GPIO26–32`), and octal PSRAM (`GPIO35–37`).

### 1.1. Core Modules (Minimum Set to Run & Demo)

| Module | Module Pin | ESP32-S3 Pin | Power | Notes |
|---|---|---|---|---|
| **Soil Moisture (Capacitive)** | `VCC` | `3.3V` | 3.3V | Never feed 5V into ADC pins |
| | `GND` | `GND` | Common GND | |
| | `AO` | **`GPIO14`** | Analog | Calibrated `4095` (dry) / `1200` (wet) |
| **DHT11 (or DHT22)** | `VCC` (`+`) | `3.3V` | 3.3V | Safe 3.3V logic |
| | `GND` (`-`) | `GND` | Common GND | |
| | `DATA` (`OUT`) | **`GPIO3`** | Digital | Firmware defaults to `DHT11`. If using **DHT22**, change `DHT11` → `DHT22` on line 10 of `src/sensors.cpp`. Bare 4-pin sensors need a `4.7kΩ–10kΩ` pull-up to `3.3V`. |
| **Pump Relay (1-Ch 5V)** | `VCC` | **`5V`** | 5V | 5V coil engages reliably; 3.3V often fails to click |
| | `GND` | `GND` | Common GND | |
| | `IN` | **`GPIO4`** | Digital | Active-LOW (`RELAY_ACTIVE_LOW = true` in `config.h`) |
| **LCD 16x2 (I2C PCF8574)** | `VCC` | **`5V`** | 5V | Best contrast at 5V |
| | `GND` | `GND` | Common GND | |
| | `SDA` | **`GPIO8`** | I2C | Auto-detects `0x27`, `0x3F`, or `0x21` |
| | `SCL` | **`GPIO9`** | I2C | Shared with BH1750 |

### 1.2. Optional Expansion Modules Supported by `hub_esp32s3`

Leave these unconnected if you do not have them — the firmware handles missing BH1750 gracefully and continues running normally:

| Module | Module Pin | ESP32-S3 Pin | Notes |
|---|---|---|---|
| **BH1750 Light Sensor (GY-302)** | `VCC / GND / SDA / SCL` | `3.3V / GND / GPIO8 / GPIO9` | Shared I2C bus, address `0x23` (`ADDR` low) |
| **Alert LED (+ resistor)** | `Anode (+) / Cathode (-)` | **`GPIO20`** / `GND` | Use `220Ω–330Ω` series resistor |
| **2-Digit 7-Segment (74HC595)** | `DIO / SCLK / RCLK` | **`GPIO5 / GPIO6 / GPIO7`** | Displays `soil_pct`; tune `SEG_COMMON_ANODE` / `SEG_SWAP_DIGITS` in `config.h` |
| **Traffic Light Module** | `R / Y / G` | **`GPIO15 / GPIO16 / GPIO17`** | Indicates `garden_state` |
| **Manual Push Button** | `Pin 1 / Pin 2` | **`GPIO18`** / `GND` | Internal pull-up; toggles pump manually |

#### ASCII Wiring Overview — Core Setup (`ESP32-S3 DevKitC-1`)
```text
                    +-------------------------+
  Soil AO --------->| GPIO14             5V   |----+---> LCD 16x2 VCC
  DHT DATA <------->| GPIO3              5V   |----|---> Relay VCC
  Relay IN <--------| GPIO4              3.3V |----+---> Soil VCC & DHT VCC
  LCD SDA <-------->| GPIO8 (SDA)        GND  |----+---> Common GND (All modules)
  LCD SCL <-------->| GPIO9 (SCL)    UART USB |<=======> PC (Flash & Serial 115200)
                    +-------------------------+
                        ESP32-S3 DevKitC-1
```

---

## 2. Node 1 — Field Node (`ESP32-C3` with Tasmota, `sg-field-node`)

Node 1 runs pre-built **Tasmota** firmware (configured via Tasmota Web UI, no custom C++ needed) and connects to the same 2.4 GHz Wi-Fi network as `sg-hub`:
- **DHT11** temperature & humidity
- **INA219** voltage/current/power sensor on **I2C** (`T01`)
- **Relay** on channel 1 (`POWER1`)
- Assign a static IP (DHCP reservation) and enter it as `TASMOTA_HOST` in `firmware/hub_esp32s3/include/secrets.h`. Set `TASMOTA_HOST ""` to disable Node 1 polling when testing the hub standalone.

---

## 3. Troubleshooting & Safety Notes

1. **No Serial output / Upload fails on ESP32-S3**: Confirm your USB cable is plugged into the **UART** port (not native USB) and is a data-capable cable.
2. **LCD backlight is on but no text appears**: Adjust the blue contrast potentiometer on the back of the I2C PCF8574 backpack.
3. **Relay triggers inverted (ON turns OFF)**: Toggle `RELAY_ACTIVE_LOW` in `firmware/hub_esp32s3/include/config.h` (`true` ↔ `false`).
4. **External pump power**: If wiring a real 5V/12V pump through the relay `COM`/`NO` contacts, always power the pump from an external supply, never from the ESP32 `3.3V` regulator.
5. **Soil calibration**: Read `soil_raw` in Serial Monitor (or `/api/status`) in dry air vs submerged water and adjust `SOIL_RAW_DRY` / `SOIL_RAW_WET` in `config.h`.
