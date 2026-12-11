# CoreIOT Device Contract — Smart Garden

Dashboard **Smart Garden** (`dashboards/smart_garden.json`) is bound to these two devices.
Access tokens are NOT stored here — copy them from CoreIOT → Devices → *device* → Copy access token.

| Device | Profile | Hardware |
|---|---|---|
| `sg-hub` | SG Hub ESP32-S3 | Node 2: **ESP32-S3 DevKitC-1** — DHT22 (`GPIO6`), BH1750 (`I2C 0x23`) + LCD 16x2 (`SDA=GPIO8`, `SCL=GPIO9`), Onboard NeoPixel (`GPIO48`). Connects directly over Wi-Fi MQTT/HTTPS and bridges Node 1 via CoreIOT Gateway API. |
| `sg-field-node` | SG Field Node ESP32-C3 | Node 1: **ESP32-C3 SuperMini** — Soil Moisture (`GPIO0`), Rain/Water Level (`GPIO3`), 5V Pump Relay (`GPIO4`). Communicates bidirectionally with `sg-hub` over **ESP-NOW (`T06`)**. |

MQTT: `app.coreiot.io:1883`, username = `sg-hub` device access token.

## 1. `sg-hub` Telemetry (`v1/devices/me/telemetry`)

| Key | Type | Meaning |
|---|---|---|
| `soil_pct`, `soil_raw` | int | Soil moisture % (calibrated, dry 3800 / wet 1300) and raw ADC from Node 1 |
| `lux` | int | BH1750 illuminance (lx) on ESP32-S3 (`I2C 0x23`) |
| `rain_pct` | int | Rain / water level % (0–100) from Node 1 |

`soil_pct`, `soil_raw` and `rain_pct` are only sent while Node 1 is online (`node1_online == true`). While it is offline — and at boot before its first ESP-NOW packet — the keys are omitted, so CoreIOT keeps the last real value with its original timestamp instead of a stale or 0 % reading.
| `temperature`, `humidity` | float, int | DHT22 on ESP32-S3 (`GPIO6`) |
| `dht_ok` | bool | `false` when DHT22 read fails |
| `relay_on` | bool | Real pump relay state on Node 1 |
| `mode` | string | `MANUAL` / `AUTO` / `SCHEDULE` / `AI` |
| `pump_trigger` | string | `MANUAL` / `SCHEDULE` / `PROFILE` / `AI` / `DEVICE` / `NONE` |
| `next_irrigation` | string | Short status text, e.g. `06:00 (SCHEDULE, 300 s)` |
| `garden_state` | string | `NORMAL` / `NEED_WATER` / `WATERING` / `HEAT_STRESS` / `FLOOD_RISK` / `NODE_OFFLINE` |
| `node1_online` | bool | Hub received ESP-NOW packet within `NODE1_OFFLINE_MS` |
| `fw_version`, `rssi`, `uptime_s`, `free_heap` | | Device health |

**Irrigation events** — sent once at pump START and once at STOP:

```json
{"irr_event":"START","irr_trigger":"PROFILE","irr_soil":37}
{"irr_event":"STOP","irr_trigger":"PROFILE","irr_duration_s":90,"irr_soil":61}
```

### RPC to `sg-hub` (`v1/devices/me/rpc/request/+`)

| Method | params | Action |
|---|---|---|
| `setPump` | `true` / `false` | Manual pump ON/OFF (trigger `MANUAL`, sent to C3 over ESP-NOW) |
| `setMode` | `"MANUAL"` / `"AUTO"` / `"SCHEDULE"` / `"AI"` | Change irrigation mode (persisted in NVS, synced to C3) |
| `getState` | – | Returns full telemetry JSON |

Pump rules (hub firmware 2.0.2):
- `setPump true` in any mode starts a manual run; `setPump false` stops any run and blocks automatic starts for 60 s.
- Changing mode hands the pump to the new mode: a manual run stops unless the new mode is `MANUAL` (AUTO restarts at once if the soil is dry).
- In `AUTO` / `SCHEDULE` / `AI`, `rain_pct >= 70` stops every run, manual ones included, and refuses `setPump true` (same rule as the C3 fail-safe).
- After the 15-min safety cut-off, automatic modes wait 10 min before watering again.
- The hub resends the relay command until the C3 reports the same relay state; the C3 switches the relay off by itself if the hub is silent for 60 s.

Reply on `v1/devices/me/rpc/response/{id}` (`{"success":true, ...}` or `{"success":false,"error":"..."}`).

### Shared Attributes (`v1/devices/me/attributes`, requested on boot + subscribed)

| Key | Default | Meaning |
|---|---|---|
| `min_soil` | `40` | `AUTO` starts pump when `soil_pct <= min_soil` and `rain_pct < rain_stop` |
| `max_soil` | `80` | `AUTO` stops at midpoint `(min_soil + max_soil) / 2` |
| `rain_stop` | `50` | Blocks/stops automatic irrigation when `rain_pct >= rain_stop` |
| `schedule` | `06:00/300,17:30/300` | `SCHEDULE` slots, `HH:MM/seconds`, local time UTC+7 |
| `fw_title`, `fw_version`, `fw_size`, `fw_checksum`, `fw_checksum_algorithm` | set by CoreIOT OTA | OTA package assigned to `sg-hub` |

### Client Attributes Sent on Connect
`local_ip`, `board`, `sta_mac`, `wifi_channel`.
OTA progress goes to telemetry: `current_fw_title`, `current_fw_version`, `fw_state`, `fw_error`.

## 2. `sg-field-node` (Node 1, ESP32-C3 SuperMini via ESP-NOW Gateway)

`sg-hub` bridges Node 1 packets to CoreIOT via the Gateway MQTT API:
```text
v1/gateway/connect    {"device":"sg-field-node","type":"SG Field Node ESP32-C3"}
v1/gateway/telemetry  {"sg-field-node":[{"soil_pct":45,"soil_raw":2675,"rain_pct":0,"relay_on":false}]}
```
Gateway RPC `v1/gateway/rpc` (`method: "setRelay"`, `params: true|false`) forwards `FieldCommandPacket` over ESP-NOW to actuate the relay on `GPIO4`.

## 3. Alarms (CoreIOT Device Profile Rules)

| Alarm | Device | Raise | Clear |
|---|---|---|---|
| Dry Soil (`CRITICAL`) | `sg-hub` | `soil_pct < min_soil` (default 40) | `soil_pct >= min_soil` |
| Flood Risk (`CRITICAL`) | `sg-field-node` | `rain_pct >= 70` | `rain_pct < 50` |
| Heat Stress (`MAJOR`) | `sg-hub` | `temperature > 38` | `temperature < 35` |
| DHT Sensor Error (`MAJOR`) | `sg-hub` | `dht_ok == false` | `dht_ok == true` |
| Node 1 Offline (`WARNING`) | `sg-hub` | `node1_online == false` | `node1_online == true` |
