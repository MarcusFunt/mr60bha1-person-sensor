# MR60BHA1 To ESP32-S3 Wiring

Use MR60BHA1 Interface 1 for firmware updates through the ESP32-S3 USB serial bridge. Do not use Interface 2 SWD/SWC pins for this bridge.

Default firmware pin mapping:

| ESP32-S3 pin | MR60BHA1 Interface 1 pin | Wire purpose |
| --- | --- | --- |
| `5V` or `VBUS` | Pin 1 `5V` | Sensor power. MR60BHA1 requires 4.6 V to 6 V and typically draws about 150 mA. |
| `GND` | Pin 2 `GND` | Common ground. Required. |
| `GPIO43` (`MR60_UART_TX_PIN`) | Pin 3 `RX` | ESP32-S3 transmits to radar. |
| `GPIO44` (`MR60_UART_RX_PIN`) | Pin 4 `TX` | ESP32-S3 receives from radar. |

Leave MR60BHA1 Interface 1 pins `S1` and `S2` disconnected for the firmware update.

Notes:

- Cross UART TX/RX exactly as shown: ESP32-S3 TX goes to radar RX, ESP32-S3 RX goes to radar TX.
- Power the ESP32-S3 from USB. The radar can be powered from the ESP32-S3 board's `5V` or `VBUS` pin only if that board can supply at least 150 mA plus margin.
- If you use an external regulated 5 V supply for the radar, connect the external supply ground to ESP32-S3 `GND`.
- Do not power the MR60BHA1 from ESP32-S3 `3V3`; the sensor needs 5 V-class power.
- The ESP32-S3 will appear on the PC as a USB serial COM port. Select that COM port in Seeed's PackageMake tool at `115200` baud.
- The default code uses `GPIO43` and `GPIO44`. If your board does not expose those pins, change `MR60_UART_RX_PIN` and `MR60_UART_TX_PIN` in `platformio.ini` and update this wiring table before wiring.
