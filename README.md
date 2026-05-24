# MR60BHA1 Presence MQTT Firmware

Arduino firmware for a Seeed Studio XIAO ESP32S3 connected to a Seeed Studio MR60BHA1 60 GHz radar module. It can be built with Arduino CLI or PlatformIO.

The sketch connects to Wi-Fi, connects to MQTT, reads MR60BHA1 UART frames, and publishes only human-presence data. Heart-rate and breathing frames are ignored.

## Hardware Wiring

Use MR60BHA1 Interface 1.

| XIAO ESP32S3 | MR60BHA1 Interface 1 | Purpose |
| --- | --- | --- |
| `5V` / `VBUS` | Pin 1 `5V` | Radar power. Use a supply with at least 150 mA plus margin. |
| `GND` | Pin 2 `GND` | Common ground. |
| `GPIO43` / `D6` | Pin 3 `RX` | XIAO TX to radar RX. |
| `GPIO44` / `D7` | Pin 4 `TX` | XIAO RX from radar TX. |

Default UART settings are `115200 8N1`.

## Configure Secrets

For Arduino CLI:

```powershell
Copy-Item arduino\mr60bha1_presence_mqtt\secrets.h.example arduino\mr60bha1_presence_mqtt\secrets.h
```

For PlatformIO:

```powershell
Copy-Item include\secrets.h.example include\secrets.h
```

Edit the copied `secrets.h` with:

- Your Wi-Fi SSID and password.
- The MQTT password from `C:\Users\marcu\Downloads\mqtt config.pdf`.
- An MQTT base topic, replacing the PDF placeholder in `mqtt/workshop/$placeholder$`.

Both `secrets.h` locations are ignored by git.

## Build And Upload With Arduino CLI

Install the libraries if needed:

```powershell
arduino-cli lib install PubSubClient ArduinoJson
```

Compile:

```powershell
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 arduino\mr60bha1_presence_mqtt
```

Upload, replacing `COMx` with the XIAO port:

```powershell
arduino-cli upload -p COMx --fqbn esp32:esp32:XIAO_ESP32S3 arduino\mr60bha1_presence_mqtt
```

Open the serial monitor if you want connection and parsing logs:

```powershell
arduino-cli monitor -p COMx -c baudrate=115200
```

## Build And Upload With PlatformIO

```powershell
pio run -e seeed_xiao_esp32s3 -t upload
```

Open the serial monitor if you want connection and parsing logs:

```powershell
pio device monitor -b 115200
```

## MQTT Output

Default broker settings from the supplied PDF:

- Host: `core-mosquitto`
- Port: `1883`
- User: `mqtt-user`
- Base topic: `mqtt/workshop/mr60bha1-workshop` unless changed in your copied `secrets.h`

The firmware publishes:

| Topic | Meaning |
| --- | --- |
| `<base>/availability` | Retained `online` / `offline` MQTT availability. |
| `<base>/state` | Retained JSON snapshot of all latest presence fields. |
| `<base>/event` | Non-retained JSON for each parsed presence UART frame. |
| `<base>/presence` | Retained `1` when present, `0` when clear. |
| `<base>/presence_text` | Retained `present` / `clear`. |
| `<base>/motion` | Retained `none`, `stationary`, `moving`, or `unknown`. |
| `<base>/motion_code` | Raw MR60BHA1 motion code. |
| `<base>/moving` | Retained `1` only for active movement. |
| `<base>/body_movement` | Body movement parameter, normally `0` to `100`. |
| `<base>/distance_cm` | Human distance in centimeters. |
| `<base>/distance_m` | Human distance in meters. |
| `<base>/position_x_m` | X body-position value in meters. |
| `<base>/position_y_m` | Y body-position value in meters. |
| `<base>/position_z_m` | Z body-position value in meters. |
| `<base>/wifi_rssi_dbm` | Wi-Fi signal strength. |
| `<base>/uptime_ms` | Device uptime. |

Presence frames are MR60BHA1 control group `0x80`:

- `0x01` presence
- `0x02` motion
- `0x03` body movement
- `0x04` distance
- `0x05` body position/orientation

The sketch also understands query replies `0x81` through `0x85` as the same fields. Frames from breathing `0x81`, sleep `0x84`, and heart-rate `0x85` control groups are not published.
