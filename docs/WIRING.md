# Hardware Wiring & Bring-up Guide

> [!IMPORTANT]
> Always **disconnect USB power** before plugging or unplugging jumper wires. Never feed `5V` into any ESP32 GPIO/ADC pin (3.3V logic max).

---

## 1. Node 1 — Field Node (`ESP32-C3 SuperMini`, `sg-field-node`)

Pin assignments match [`firmware/node_field_c3/include/config.h`](../firmware/node_field_c3/include/config.h). Only **`GPIO0–GPIO4` belong to `ADC1`** on ESP32-C3 (safe while ESP-NOW/Wi-Fi is active; `GPIO2` is a strapping pin and `GPIO5` is `ADC2`, so both are avoided).

| Component | Module Pin | ESP32-C3 SuperMini Pin | Power | Notes |
|---|---|---|---|---|
| **Soil Moisture** | `VCC` | `3.3V` | 3.3V | Keep at 3.3V so `AO` stays within 0–3.3V |
| | `GND` | `GND` | Common GND | |
| | `AO` | **`GPIO0`** | Analog (`ADC1_CH0`) | |
| **Rain / Water Level** | `VCC` | `3.3V` | 3.3V | |
| | `GND` | `GND` | Common GND | |
| | `AO` | **`GPIO3`** | Analog (`ADC1_CH3`) | Avoids `GPIO2` strapping pin |
| **1-Ch 5V Relay** | `VCC` | **`5V`** *(or `VBUS`)* | 5V | 5V coil clicks reliably; 3.3V often fails |
| | `GND` | `GND` | Common GND | |
| | `IN` | **`GPIO4`** | Digital OUT | Active-LOW (`RELAY_ACTIVE_LOW = true`) |
| *Onboard LED* | *(built-in)* | `GPIO8` | Internal | Blinks on ESP-NOW TX status (active-LOW) |

```text
                   +-----------------------+
  Soil AO -------->| GPIO0 (ADC1)   5V     |--------> Relay VCC
  Rain AO -------->| GPIO3 (ADC1)   GND    |----+---> Relay GND & Sensors GND
  Relay IN <-------| GPIO4 (OUT)    3.3V   |----|---> Soil & Rain VCC
                   |                GPIO8  |---> Onboard LED
                   +-----------------------+
                      ESP32-C3 SuperMini
```

---

## 2. Node 2 — Central Hub (`ESP32-S3 UNO N16R8`, `sg-hub`)

Pin assignments match [`firmware/hub_esp32s3/include/config.h`](../firmware/hub_esp32s3/include/config.h). These pins avoid strapping pins (`GPIO0`, `GPIO45`, `GPIO46`), native USB (`GPIO19`, `GPIO20`), flash (`GPIO26–32`), and Octal PSRAM (`GPIO35–37`, reserved on N16R8 boards).

> [!NOTE]
> On an **ESP32-S3 UNO** board, always match the **`IO6` / `IO8` / `IO9`** GPIO silkscreen labels (NOT classic Arduino Uno `D6` / `D8` / `D9` numbers, which often map to different ESP32-S3 GPIOs).

| Component | Module Pin | ESP32-S3 Pin | Power | Notes |
|---|---|---|---|---|
| **DHT22** | `VCC` (`+`) | `3.3V` | 3.3V | |
| | `GND` (`-`) | `GND` | Common GND | |
| | `DATA` (`OUT`) | **`GPIO6`** | Digital | Bare 4-pin DHT22 needs a `4.7kΩ–10kΩ` pull-up to `3.3V` |
| **BH1750 (GY-302)** | `VCC` | `3.3V` | 3.3V | Shared I2C bus with LCD |
| | `GND` | `GND` | Common GND | |
| | `SDA` | **`GPIO8`** | I2C | Shared with LCD |
| | `SCL` | **`GPIO9`** | I2C | Shared with LCD |
| | `ADDR` | `GND` *(or floating)* | `0x23` | I2C address `0x23` |
| **LCD 16x2 I2C** | `VCC` | **`5V`** | 5V | Best contrast at 5V |
| | `GND` | `GND` | Common GND | |
| | `SDA` | **`GPIO8`** | I2C | Auto-detects `0x27`, `0x3F`, or `0x21` |
| | `SCL` | **`GPIO9`** | I2C | |
| *Onboard NeoPixel* | *(built-in)* | `GPIO48` | Internal | `GPIO38` on some DevKit clones (update `PIN_STATUS_LED` if needed) |

```text
                   +-------------------------+
  DHT22 DATA <---->| GPIO6              5V   |--------> LCD 16x2 VCC
  LCD + BH1750 SDA | GPIO8 (SDA)        3.3V |----+---> DHT22 VCC & BH1750 VCC
  LCD + BH1750 SCL | GPIO9 (SCL)        GND  |----+---> Common GND (All modules)
                   |                  GPIO48 |---> Onboard RGB NeoPixel
                   +-------------------------+
                       ESP32-S3 UNO N16R8
```

---

## 3. Bring-up & Flashing Order (Important for ESP-NOW)

1. **Flash `firmware/hub_esp32s3` first**:
   - Copy `firmware/hub_esp32s3/include/secrets.example.h` to `secrets.h` and fill in your 2.4 GHz Wi-Fi and CoreIOT `sg-hub` token.
   - Upload and open Serial Monitor (`115200`). Look for:
     `[SENSORS] DHT22 ready | BH1750 OK (0x23)`
     `[WIFI] Connected! IP=... | Channel=<N> | STA MAC=<AA:BB:CC:DD:EE:FF>`
2. **Flash `firmware/node_field_c3` second**:
   - Paste `<AA:BB:CC:DD:EE:FF>` into `HUB_MAC` inside `firmware/node_field_c3/include/config.h`.
   - No need to copy `<N>`: the C3 finds the hub's channel itself. On boot it uses the last channel that worked; after ~6 s without ACKs it scans channels 1–13 and logs `[C3] Hub found on channel <N>`. This keeps working when a hotspot/router changes channel.
   - Upload (`pio run -e esp32c3 -t upload`). If flashing C3 fails to enter bootloader, hold **BOOT**, tap **RST**, then release **BOOT**.
3. **Verify bidirectional link**:
   - LCD page 2 shows `Lux <val> R<y>%` and `C3OK`.
   - Open `http://<hub-ip>/` in a browser and click **Pump ON / OFF** — the Relay on the ESP32-C3 should click immediately.
   - If the Relay turns ON/OFF inverted, flip `RELAY_ACTIVE_LOW` in `firmware/node_field_c3/include/config.h`.
   - If the LCD backlight is on with no text, turn the blue contrast potentiometer on the back of the I2C module.
