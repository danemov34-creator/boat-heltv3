# Wiring: Heltec Commander → SpeedyBee F405 V3 (ArduPilot MAVLink)

**Task:** M.HELTec.CMD.ARDUPILOT.1 — read-only telemetry only.

## Signal wiring (UART3 on SpeedyBee)

| Heltec CMD | SpeedyBee F405 V3 | Notes |
|------------|-------------------|-------|
| **GPIO20 TX** | **R3 / RX3** (UART3 RX) | Cross: Commander TX → FC RX |
| **GPIO19 RX** | **T3 / TX3** (UART3 TX) | Cross: Commander RX ← FC TX |
| **GND** | **GND** | Common ground required |

Do **not** use the FC USB port for Commander runtime link. USB is for Mission Planner / configuration only.

## Pin notes (Heltec WiFi LoRa 32 V3)

Default build flags (`commander/platformio.ini`):

- `ARGO_FC_UART_TX_PIN=20`
- `ARGO_FC_UART_RX_PIN=19`
- `ARGO_FC_UART_BAUD=57600`

On-board OLED uses **GPIO17 (SDA)** and **GPIO18 (SCL)** for I2C — **do not** use GPIO17/18 for FC MAVLink UART.

### USB D-/D+ warning

**GPIO19** and **GPIO20** are the ESP32-S3 **native USB D-** and **D+** pins.

In the current main branch, **TX12 USB Host is frozen / not in use**, so GPIO19/GPIO20 are **allowed for FC MAVLink UART** on Commander.

If USB Host on Commander is enabled in a future build, FC UART must be moved to other free GPIOs via `platformio.ini`.

Override example:

```ini
-DARGO_FC_UART_TX_PIN=4
-DARGO_FC_UART_RX_PIN=5
-DARGO_FC_UART_BAUD=57600
```

## ArduPilot parameters (SpeedyBee UART3)

| Parameter | Value | Meaning |
|-----------|-------|---------|
| `SERIAL3_PROTOCOL` | **2** | MAVLink2 |
| `SERIAL3_BAUD` | **57** | 57600 baud |

After changing parameters, **reboot the flight controller**.

## Safety

- Read-only: Commander parses telemetry only.
- No ARM/DISARM, no RC_OVERRIDE, no motor/servo outputs from Commander.
