# Pico 2 Sensor Node — Troyka 10-DOF v2 (I2C)

Firmware for Raspberry Pi Pico 2 reading **Ampereka Troyka IMU 10-DOF v2** magnetometer (LIS3MDL) over I2C and reporting to Heltec CMD over UART.

## Build

```powershell
python -m platformio run -e pico2_sensor_node
```

Output: `.pio/build/pico2_sensor_node/firmware.uf2`

## Wiring (Pico 2)

| Troyka IMU | Pico 2 |
|------------|--------|
| **G** | **GND** |
| **V** | **3V3** |
| **C** (SCL) | **GP5** |
| **D** (SDA) | **GP4** |

No CS / A0 / A1 jumpers on this module — four wires only.

Expected I2C devices on Troyka 10-DOF v2 (default addresses):

| Sensor | Chip | Address |
|--------|------|---------|
| Accelerometer | LIS331DLH | 0x18 |
| Gyroscope | L3G4250D | 0x68 |
| Magnetometer | LIS3MDL | 0x1C |
| Barometer | LPS25HB | 0x5C |

Firmware uses **LIS3MDL** (`0x1C` / `0x1E`) for magnetometer readings.

### Pico 2 → CMD

| Pico 2 | CMD (Heltec) |
|--------|--------------|
| GP8 (TX) | GPIO15 (RX) |
| GND | GND |

115200 8N1, JSON Lines.

## Monitor commands (USB)

- `mag_init` / `mag_status` — init and read magnetometer
- `i2c_scan` — scan LIS3MDL addresses (`0x1C`, `0x1E`)
- `i2c_debug` — raw ACK scan (0x03–0x77) + SDA/SCL idle levels
- `sensor_status_once` — one JSON line to CMD UART
- `help`

## Local test tool

```powershell
python tools/pico_mag_check.py COM34
```

See `docs/protocols/pico2_sensor_node_contract.md`.
