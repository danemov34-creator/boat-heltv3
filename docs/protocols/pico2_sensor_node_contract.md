# Pico 2 Sensor Node Contract — M.PICO2.SENSORS.MLX90393.1

**Task:** M.PICO2.SENSORS.MLX90393.1  
**Firmware path:** `navigation/pico2_sensor_node/`  
**PlatformIO env:** `pico2_sensor_node`

## Architecture

```
CJMCU-90393 / MLX90393
  → I2C (Pico 2 GP4/GP5, i2c0)
  → Pico 2 sensor node firmware
  → UART JSON Lines (Pico GP8 TX → CMD GPIO15 RX @ 115200)
  → Heltec CMD parser
  → LoRa compact `mg` block
  → TX Gateway expansion
  → NSU USB → А.Р.Г.О
```

Pico 2 **owns** the MLX90393 driver and I2C bus. CMD **does not** talk to MLX90393 directly.

## Wiring

| Signal | Pico 2 | CJMCU-90393 | Notes |
|--------|--------|-------------|-------|
| SDA | GP4 | SDA | 3.3 V logic |
| SCL | GP5 | SCL | 100 kHz default |
| VCC | 3V3 | VCC | |
| GND | GND | GND | |

| Signal | Pico 2 | Heltec CMD | Notes |
|--------|--------|------------|-------|
| TX | GP8 | GPIO15 (RX) | JSON Lines only |
| GND | GND | GND | Common ground required |

## Build flags

| Flag | Default | Purpose |
|------|---------|---------|
| `ENABLE_PICO2_SENSOR_NODE` | `true` | Enable sensor node firmware |
| `ENABLE_MLX90393_ON_PICO2` | `true` | Enable MLX90393 driver |
| `PICO2_I2C_SDA` | 4 | I2C SDA pin |
| `PICO2_I2C_SCL` | 5 | I2C SCL pin |
| `PICO2_CMD_UART_TX` | 8 | UART to CMD |
| `PICO2_CMD_UART_BAUD` | 115200 | Baud rate |

## I2C address scan

Allowed 7-bit display addresses (Wire uses `addr >> 1`):

- `0x18`, `0x19`, `0x1A`, `0x1B`

Driver scans all allowed addresses; first responding device wins.

## Message: `pico_sensor_status`

One JSON object per line on CMD UART (and USB debug mirror for monitor commands).

```json
{
  "v": 1,
  "src": "pico2",
  "dst": "cmd",
  "t": "pico_sensor_status",
  "mid": "pico-sensors-001",
  "p": {
    "node_id": "PICO2-SENSOR-001",
    "uptime_ms": 123456,
    "sensors": {
      "magnetometer": { "...": "see magnetic_sensor_contract.md" }
    }
  }
}
```

**Rate:** 1 Hz default. Raw stream disabled by default.

## Optional: `pico_mag_raw`

Enabled only via monitor command `mag_raw_on` (2–5 Hz). Not mixed into normal status stream.

## Pico 2 monitor commands (USB Serial)

| Command | Action |
|---------|--------|
| `mag_status` | Human-readable magnetometer status |
| `mag_raw_on` | Enable raw JSON stream |
| `mag_raw_off` | Disable raw stream (default) |
| `sensor_status_once` | Emit one `pico_sensor_status` JSON line |
| `help` | List commands |

## Safety

- Telemetry / passport only
- `used_for_heading=false`, `used_for_control=false` in all messages
- No motor, navigation, route, mission, swarm, manual_control
- No ArduPilot compass parameter writes

## Samples

`docs/export_for_argo/samples/pico_sensor_status_mlx90393_*.synthetic.jsonl`

## Hardware acceptance

Deferred until combined flashing stage. See `docs/testing/pico2_mlx90393_sensor_test_plan.md`.
