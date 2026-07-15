# FC MAVLink Read-Only Protocol (Commander)

**Scope:** Heltec Commander ↔ ArduPilot over UART MAVLink2. **Read-only** — no control commands.

## Architecture

```
TX Gateway → LoRa → Heltec CMD → UART MAVLink2 → SpeedyBee F405 V3 / ArduPilot
```

## Transport

| Field | Value |
|-------|-------|
| Protocol | MAVLink v2 (STX `0xFD`) |
| Default baud | 57600 |
| Default UART | `HardwareSerial(1)` |
| Default pins | TX=GPIO20, RX=GPIO19 |

GPIO17/GPIO18 are reserved for OLED I2C. GPIO19/GPIO20 are ESP32-S3 USB D-/D+; allowed for FC UART while TX12 USB Host remains frozen on Commander.

## Parsed messages (inbound only)

| MAVLink ID | Message | Fields used |
|------------|---------|-------------|
| 0 | HEARTBEAT | `custom_mode`, `autopilot`, `vehicle_type`, `base_mode`, `system_status`, armed (bit 7) |
| 1 | SYS_STATUS | `voltage_battery`, `current_battery`, `battery_remaining` |
| 24 | GPS_RAW_INT | `fix_type`, `satellites_visible` |
| 33 | GLOBAL_POSITION_INT | optional (reserved) |
| 253 | STATUSTEXT | `severity`, `text` |

**Connection:** `connected=true` when HEARTBEAT age ≤ 3000 ms.

## LoRa veh_hb extension (compact)

When FC link enabled, Commander adds to LoRa `veh_hb`:

```json
"fc": true,
"fca": 120,
"arm": false,
"mode": 0,
"bat": 12.1,
"gps": 3,
"sats": 10
```

## REST API (CMD Web AP)

| Method | Path | Description |
|--------|------|-------------|
| GET | `/api/fc/status` | Full FC snapshot |
| POST | `/api/fc/reset-stats` | Reset RX counters / status text only |

## Forbidden (not implemented)

- ARM / DISARM
- MANUAL_CONTROL / RC_OVERRIDE
- SET_MODE / mission commands
- Motor / servo / SpeedyBee output control

## Compile flags

See `commander/include/fc_mavlink_config.h` and `commander/platformio.ini`.
