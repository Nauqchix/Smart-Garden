# CoreIOT device contract — Smart Garden

Dashboard **Smart Garden** (`dashboards/smart_garden.json`, 6 states: Overview, Irrigation, Sensors,
Node 1 & Power, Alarms, Devices) is bound to these two devices.
Access tokens are NOT stored here — copy them from CoreIOT → Devices → *device* → Copy access token.

| Device | Profile | Hardware |
|---|---|---|
| `sg-hub` | SG Hub ESP32-S3 | Node 2: **ESP32-S3 DevKitC-1 — the same board as `Watering_System_gateway`** (PlatformIO `board = esp32-s3-devkitc-1`). Pins kept from that project: soil (GPIO14), DHT11 (GPIO3), pump relay (GPIO4, active-LOW), LCD I2C 0x27 (SDA 8 / SCL 9), alert LED (GPIO20 — use the UART USB port, GPIO20 is native-USB D+). Plus BH1750 (same I2C bus, 0x23), 7-seg 74HC595, traffic light. Connects **directly over Wi-Fi MQTT**. Marked as gateway so it can also forward Node 1. |
| `sg-field-node` | SG Field Node Tasmota | Node 1: ESP32-C3 Tasmota, DHT11, INA219, relay (channel 1) |

MQTT: `app.coreiot.io:1883`, username = device access token.

## 1. `sg-hub` telemetry (`v1/devices/me/telemetry`)

| Key | Type | Meaning |
|---|---|---|
| `soil_pct`, `soil_raw` | int | soil moisture % (calibrated, dry 4095 / wet 1200) and raw ADC |
| `temperature`, `humidity` | float, int | DHT11 on the S3 |
| `dht_ok` | bool | false when the DHT11 read fails (same as `DHT error` in the serial firmware) |
| `lux` | int | BH1750 |
| `relay_on` | bool | real pump relay state |
| `mode` | string | `MANUAL` / `AUTO` / `SCHEDULE` / `AI` |
| `pump_trigger` | string | who is running the pump now: `MANUAL` / `SCHEDULE` / `PROFILE` / `AI` / `DEVICE` / `NONE` |
| `next_irrigation` | string | short text, e.g. `06:00 (SCHEDULE, 300 s)` |
| `garden_state` | string | `NORMAL` / `NEED_WATER` / `WATERING` / `HEAT_STRESS` / `NODE_OFFLINE` (drives the traffic light) |
| `node1_online` | bool | hub can reach Node 1 |
| `fw_version`, `rssi`, `uptime_s`, `free_heap` | | health |

**Irrigation events** — send once at pump START and once at STOP (same message, one timestamp):

```json
{"irr_event":"START","irr_trigger":"PROFILE","irr_soil":39}
{"irr_event":"STOP","irr_trigger":"PROFILE","irr_duration_s":360,"irr_soil":61}
```

### RPC to `sg-hub` (`v1/devices/me/rpc/request/+`)

| Method | params | Action |
|---|---|---|
| `setPump` | `true` / `false` | manual pump ON/OFF (trigger `MANUAL`, highest priority) |
| `setMode` | `"MANUAL"` / `"AUTO"` / `"SCHEDULE"` / `"AI"` | change irrigation mode (saved in NVS, survives reboot), then publish the new `mode` |
| `getState` | – | returns the full telemetry object (debug) |

Reply on `v1/devices/me/rpc/response/{id}` (`{"success":true, ...}` or `{"success":false,"error":"..."}`)
and publish the new `relay_on` / `mode` right away so the switch and cards update.

### Shared attributes (`v1/devices/me/attributes`, request on boot + subscribe)

| Key | Default | Meaning |
|---|---|---|
| `min_soil` | 40 | AUTO starts the pump when `soil_pct <= min_soil` |
| `max_soil` | 80 | AUTO stops at the midpoint `(min_soil + max_soil) / 2` |
| `schedule` | `06:00/300,17:30/300` | SCHEDULE mode slots, `HH:MM/seconds`, comma separated, local time UTC+7 |
| `fw_title`, `fw_version`, `fw_size`, `fw_checksum`, `fw_checksum_algorithm` | set by CoreIOT OTA | OTA package assigned to the device |

Edited from the dashboard (Irrigation → Irrigation settings), OTA keys from CoreIOT → OTA updates.

### Irrigation rules (ported from `Watering_System_gateway/gateway_v3_no_pump_cmd.py`)

| Mode | Starts the pump | Stops the pump |
|---|---|---|
| MANUAL | only `setPump`, local web page or push button | `setPump(false)` |
| AUTO (trigger `PROFILE`) | `soil_pct <= min_soil` | soil reaches `(min+max)/2` |
| SCHEDULE | each slot of `schedule` (up to 60 s late, once a day) | after the slot duration |
| AI | `ai_should_water()` in `include/ai_model.h` (baseline rules, replace with TinyML export) | 90 s burst or midpoint, then 10 min cooldown |

- Priority: MANUAL 100 > SCHEDULE 75 > PROFILE 50 > AI 25. SCHEDULE gets 101 when the soil is below `min_soil`.
- Manual OFF stops any run and blocks AUTO/AI for 60 s.
- Switching mode stops an automatic run that belongs to the old mode; a manual run keeps going.
- Safety cut-off: no run lasts longer than 15 min.

### Client attributes sent on connect

`local_ip` (open `http://<local_ip>/` for the on-device web page), `board`, `node1_host`.
OTA progress goes to telemetry: `current_fw_title`, `current_fw_version`, `fw_state`, `fw_error`.

## 2. `sg-field-node` (Node 1, Tasmota)

| Key | Unit | Tasmota field |
|---|---|---|
| `temperature`, `humidity` | °C, % | `DHT11.Temperature`, `DHT11.Humidity` |
| `voltage`, `current`, `power` | V, A, W | `INA219.Voltage`, `INA219.Current`, `INA219.Power` |
| `relay_on` | bool | `POWER1` |
| `rssi` | dBm | `Wifi.Signal` |

RPC `setRelay` (`true` / `false`) → `Power1 On/Off`.

Tasmota cannot subscribe to the CoreIOT RPC topic, so the hub forwards it through the gateway API:
the hub reads `http://<tasmota-ip>/cm?cmnd=Status%2010` and publishes

```
v1/gateway/connect    {"device":"sg-field-node","type":"SG Field Node Tasmota"}
v1/gateway/telemetry  {"sg-field-node":[{"temperature":31.7,"humidity":62,"voltage":5.03,
                        "current":0.011,"power":0.06,"relay_on":false,"rssi":-60}]}
```

and handles `v1/gateway/rpc` → `{"device":"sg-field-node","data":{"id":1,"method":"setRelay","params":true}}`
by calling `http://<tasmota-ip>/cm?cmnd=Power1%20On`, then replying
`{"device":"sg-field-node","id":1,"data":{"success":true}}`.

## 3. Alarms (device profile alarm rules)

| Alarm | Device | Raise | Clear |
|---|---|---|---|
| Dry Soil (CRITICAL) | sg-hub | `soil_pct < min_soil` (attribute, default 40) | `soil_pct >= min_soil` |
| Heat Stress (MAJOR) | sg-hub, sg-field-node | `temperature > 38` | `temperature < 35` |
| DHT Sensor Error (MAJOR) | sg-hub | `dht_ok == false` | `dht_ok == true` |
| Node 1 Offline (WARNING) | sg-hub | `node1_online == false` | `node1_online == true` |
| Over Current (MAJOR) | sg-field-node | `current > 1.0` A | `current < 0.8` A |
