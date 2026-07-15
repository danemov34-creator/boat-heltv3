# ESP32 WROOM — Troyka IMU + NEO-M8N GPS + NavBus

Firmware for **ESP32 WROOM**: Troyka 10-DOF v2 (**LIS331DLH + I3G4250D + LIS3MDL**) over I2C + u-blox NEO-M8N over UART + **NavBus UART** telemetry to Heltec Commander.

**Role:** navigation telemetry only — **no** motor/rudder control.

IMU `nav_imu`: real accel/gyro/mag + fused roll/pitch/yaw.

## Wiring

### Troyka IMU (I2C)

| Troyka | ESP32 |
|--------|-------|
| **G** | GND |
| **V** | 3V3 |
| **C** (SCL) | **GPIO22** |
| **D** (SDA) | **GPIO21** |

### NEO-M8N GPS (UART)

| GPS | ESP32 |
|-----|-------|
| **TX** | **GPIO16** (Serial2 RX) |
| **GND** | GND |
| **VCC** | 3V3 or 5V |

### NavBus → Heltec Commander

| WROOM | Commander |
|-------|-----------|
| **GPIO25 TX** | **GPIO33** NavBus RX |
| GND | GND |
| (optional) GPIO26 RX | GPIO34 NavBus TX |

Baud **115200**. Protocol: `docs/protocols/navbus_wroom.md` in repo root.

### AJ-SR04M / JSN-SR04T depth (Mode 1 Trig/Echo)

Default if **R19 is empty** (open pads) — HC-SR04-compatible pulse mode.  
([Ezlo UART tutorial](https://pi.ezlo.com/tutorials-and-kits/jsn-sr04t-ultrasonic-sensor/) needs R19=47k — not our case.)

| Module silk | ESP32 |
|-------------|-------|
| **VCC** | **5V** |
| **GND** | GND |
| **Trig** (or RX silk) | **GPIO18** |
| **Echo** (or TX silk) | **GPIO19** via **10k + 20k** divider |

```
Echo --[10k]--+-- GPIO19
              |
            [20k]
              |
             GND
```

| R19 | Mode |
|-----|------|
| **empty** | Mode 1 Trig/Echo ← **you** |
| 47 kΩ | UART trigger (Ezlo-style) |
| 120 kΩ | UART auto |

### Depth filtering (built-in)

1. Reject out of range (< 20 cm or > 800 cm)
2. Reject spikes (> 40 cm jump vs filtered value)
3. **Median** over last 5 valid samples
4. **EMA** (α=0.25) on median → `filtered_cm` / `depth_m`

Output fields: `raw_cm`, `filtered_cm`, `depth_m`, `rejected` (outlier count).

### LEDs

| LED | GPIO | Meaning |
|-----|------|---------|
| **IMU** | **GPIO2** (built-in) | blink = IMU OK, slow = no IMU, fast = error |
| **GPS** | **GPIO4** | off = no NMEA, blink = bytes/no fix, **solid = fix** |

Wire external LED + resistor to GPIO4 if the board has only one built-in LED.

## Build / flash

```powershell
cd C:\Users\Home\Desktop\boat-heltec\navigation\esp32_troyka_imu
python -m platformio run -e esp32_troyka_imu -t upload --upload-port COM15
```

## Commands (115200)

| Command | Description |
|---------|-------------|
| `gps` | immediate GPS status JSON |
| `depth` / `depth_status` | filtered depth reading |
| `gps_raw_on` / `gps_raw_off` | NMEA echo |
| `mag_status` | IMU status |
| `i2c_debug` | full I2C scan |
| `help` | all commands |

## GPS status example (no fix)

```json
{"t":"gps_status","p":{"enabled":true,"gps_ok":true,"has_fix":false,"rx_bytes":1200,"sats":0}}
```

## GPS with fix

```json
{"t":"gps_status","p":{"gps_ok":true,"has_fix":true,"fix":3,"sats":10,"lat":55.12,"lon":37.12}}
```
