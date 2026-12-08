# Hardware Wiring & Bring-up Guide

> [!IMPORTANT]
> Always **disconnect USB power** before plugging or unplugging jumper wires. Double-check `5V` vs `3.3V` rails so GPIO pins (3.3V logic max) are never exposed to 5V.

---

## 1. Bill of Materials (User's Hardware)

| # | Component | Host Board | Interface | Power Rail |
|---|---|---|---|---|
| 1 | **ESP32-S3 DevKit** | Central Hub | Wi-Fi / ESP-NOW / I2C / USB-C | 5V via USB-C |
| 2 | **ESP32-C3 SuperMini** | Field Node | ESP-NOW / ADC1 / GPIO / USB-C | 5V via USB-C |
| 3 | **LCD 16x2 with I2C Backpack** | ESP32-S3 | I2C (`0x27` / `0x3F` / `0x21`) | 5V |
| 4 | **DHT22 Sensor** | ESP32-S3 | 1-Wire Digital | 3.3V |
| 5 | **Soil Moisture Sensor** | ESP32-C3 Mini | Analog (`AO`) | 3.3V |
| 6 | **Light Sensor (LDR Module)** | ESP32-C3 Mini | Analog (`AO`) | 3.3V |
| 7 | **Rain / Water Level Sensor** | ESP32-C3 Mini | Analog (`AO`) | 3.3V |
| 8 | **1-Channel 5V Relay Module** | ESP32-C3 Mini | Digital (`IN`) | 5V (`5V`/`VBUS`) |

*(Note: If your light sensor is an I2C module such as **BH1750** without an `AO` pin, connect it to the shared I2C bus on the **ESP32-S3 DevKit** at `SDA=GPIO8`, `SCL=GPIO9` alongside the LCD.)*

---

## 2. Pin Assignment Tables

### 2.1. Node 1 — ESP32-C3 SuperMini (`node_field_c3`)

On ESP32-C3, **only `GPIO0–GPIO4` belong to `ADC1`**, which remains reliable while Wi-Fi/ESP-NOW is active (`GPIO5` is `ADC2` and conflicts with Wi-Fi; `GPIO2` is a strapping pin and should be avoided for analog sensors):

| Component | Module Pin | ESP32-C3 SuperMini Pin | Notes |
|---|---|---|---|
| **Soil Moisture** | `VCC` | `3.3V` | Keep at 3.3V so `AO` never exceeds 3.3V |
| | `GND` | `GND` | Common ground |
| | `AO` | **`GPIO0`** | `ADC1_CH0` |
| **Light Sensor (LDR)** | `VCC` | `3.3V` | 3.3V supply |
| | `GND` | `GND` | Common ground |
| | `AO` | **`GPIO1`** | `ADC1_CH1` |
| **Rain / Water Level** | `VCC` | `3.3V` | 3.3V supply |
| | `GND` | `GND` | Common ground |
| | `AO` | **`GPIO3`** | `ADC1_CH3` (avoids `GPIO2` strapping pin) |
| **1-Ch Relay Module** | `VCC` | **`5V`** *(or `VBUS`)* | 5V coil engages reliably; 3.3V often fails to click |
| | `GND` | `GND` | Common ground with C3 |
| | `IN` | **`GPIO4`** | Most modules are active-LOW (`RELAY_ACTIVE_LOW = true`) |
| *Onboard LED* | *(built-in)* | `GPIO8` | Blinks on ESP-NOW TX status (active-LOW) |

#### ASCII Wiring Diagram — ESP32-C3 SuperMini
```text
                   +-----------------------+
  Soil AO -------->| GPIO0 (ADC1)   5V     |--------> Relay VCC
  Light AO ------->| GPIO1 (ADC1)   GND    |----+---> Relay GND & Sensors GND
  Rain AO -------->| GPIO3 (ADC1)   3.3V   |----|---> Soil / Light / Rain VCC
  Relay IN <-------| GPIO4 (OUT)    GPIO8  |---> Onboard LED
                   +-----------------------+
                      ESP32-C3 SuperMini
```

---

### 2.2. Node 2 — Generic ESP32-S3 DevKit (`hub_esp32s3`)

These pins avoid boot strapping pins (`GPIO0`, `GPIO3`, `GPIO45`, `GPIO46`), USB D-/D+ (`GPIO19`, `GPIO20`), and Octal PSRAM pins (`GPIO35–GPIO37` on N16R8 boards):

| Component | Module Pin | ESP32-S3 DevKit Pin | Notes |
|---|---|---|---|
| **LCD 16x2 I2C** | `VCC` | **`5V`** *(or `VBUS`)* | 16x2 HD44780 contrast is best at 5V |
| | `GND` | `GND` | Common ground |
| | `SDA` | **`GPIO8`** | Default I2C SDA in `config.h` |
| | `SCL` | **`GPIO9`** | Default I2C SCL in `config.h` |
| **DHT22** | `VCC` (`+`) | `3.3V` | Safe 3.3V supply |
| | `GND` (`-`) | `GND` | Common ground |
| | `DATA` (`OUT`) | **`GPIO6`** | Bare 4-pin DHT22 needs a `4.7kΩ–10kΩ` pull-up resistor to `3.3V` (PCB modules already include one) |
| *Onboard NeoPixel* | *(built-in)* | `GPIO48` | Standard ESP32-S3-DevKitC-1 RGB LED (some clones use `GPIO38`; update `PIN_NEOPIXEL` if needed) |

#### ASCII Wiring Diagram — ESP32-S3 DevKit
```text
                   +-----------------------+
  DHT22 DATA <---->| GPIO6          5V     |--------> LCD 16x2 VCC
  LCD SDA <------->| GPIO8 (SDA)    GND    |----+---> LCD & DHT22 GND
  LCD SCL <------->| GPIO9 (SCL)    3.3V   |----|---> DHT22 VCC
                   |                GPIO48 |---> Onboard RGB NeoPixel
                   +-----------------------+
                       ESP32-S3 DevKit
```

---

## 3. Electrical Safety & Troubleshooting Notes

1. **Relay Polarity (Active-LOW vs Active-HIGH)**:
   - Most blue 1-channel relay boards turn ON when `IN` is `LOW`. If your relay works inverted, flip `RELAY_ACTIVE_LOW` in `firmware/node_field_c3/include/config.h` between `true` and `false`.
   - If you connect a real 5V/12V pump across `COM / NO`, **power the pump from an external supply**, never from the ESP32 `3.3V` pin.
2. **LCD I2C Address & Contrast**:
   - Generic PCF8574 backpacks usually use `0x27` or `0x3F`. The firmware automatically scans `{0x27, 0x3F, 0x21}` and prints all detected I2C devices on Serial.
   - If the backlight turns on but no characters appear, turn the blue potentiometer on the back of the I2C backpack with a small screwdriver.
3. **Probe Corrosion**:
   - Resistive soil and rain probes corrode if left powered continuously in wet soil. Insert probes for testing/demo and wipe them dry afterward.
4. **ADC Calibration (`RAW -> %`)**:
   - Open the C3 Serial Monitor and record `raw` readings in dry air vs submerged water, then update `SOIL_DRY_RAW`, `SOIL_WET_RAW`, `LIGHT_DARK_RAW`, `LIGHT_BRIGHT_RAW`, `RAIN_DRY_RAW`, and `RAIN_WET_RAW` in `firmware/node_field_c3/include/config.h`.
5. **ESP32-C3 SuperMini Upload / Serial Issues**:
   - Keep `ARDUINO_USB_MODE=1` and `ARDUINO_USB_CDC_ON_BOOT=1` enabled (already configured in `platformio.ini`).
   - If flashing fails, hold **BOOT**, press and release **RST**, then release **BOOT** before clicking Upload.

---

## 4. Hardware Bring-up Checklist

- [ ] **ESP32-S3**: Serial Monitor prints `STA MAC Address` and detects the LCD I2C address.
- [ ] **ESP32-S3**: LCD clearly shows `SmartGarden` and `FW v1.0.0`.
- [ ] **ESP32-S3**: DHT22 reports valid temperature and humidity (not `NaN`).
- [ ] **ESP32-C3**: Soil, light, and rain raw ADC values respond cleanly when tested.
- [ ] **ESP32-C3**: Relay clicks and its indicator LED switches cleanly via `GPIO4`.
- [ ] **Dual-Board**: ESP32-S3 receives `SensorPacket` via ESP-NOW and sends `CommandPacket` back to toggle the Relay on C3.
