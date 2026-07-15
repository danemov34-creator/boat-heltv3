# Magnetic Sensor Contract — MLX90393 on Pico 2

**Task:** M.PICO2.SENSORS.MLX90393.1  
**Module:** CJMCU-90393 (MLX90393)  
**Owner:** Pico 2 sensor node (`navigation/pico2_sensor_node/`)

## Role

- Read magnetic field x/y/z (µT), magnitude, temperature
- Report normalized status to CMD via `pico_sensor_status`
- **Not** a heading source for control
- **Not** integrated as ArduPilot compass

## Magnetometer block fields

| Field | Type | Notes |
|-------|------|-------|
| `present` | bool | I2C device detected |
| `source` | string | Always `"pico2_i2c"` |
| `model` | string | `"MLX90393"` |
| `module` | string | `"CJMCU-90393"` |
| `ok` | bool | Last read cycle healthy |
| `status` | string | See status values below |
| `address` | string | e.g. `"0x18"` when present |
| `bus` | string | e.g. `"i2c0"` |
| `calibrated` | bool | Soft-iron calibration state |
| `calibration_state` | string | `uncalibrated` \| `factory_default` \| `soft_iron_pending` \| `calibrated` |
| `x_uT`, `y_uT`, `z_uT` | float | Field components |
| `magnitude_uT` | float | `sqrt(x²+y²+z²)` |
| `temperature_c` | float | Die temperature when available |
| `age_ms` | int | Sample age |
| `samples` | int | Successful read count |
| `read_errors` | int | Failed read count |
| `saturated` | bool | Saturation detected |
| `used_for_heading` | bool | Always **false** |
| `used_for_control` | bool | Always **false** |

### Status values

| Status | Meaning |
|--------|---------|
| `ok` | Fresh valid reading |
| `not_detected` | No I2C response on allowed addresses |
| `stale` | Detected but no fresh sample |
| `read_error` | Read failure (increments `read_errors`) |
| `saturated` | Field out of range |
| `uncalibrated` | Present but not calibrated |
| `pico2_not_seen` | CMD-side: no UART status within timeout |

## CMD export

### `passport_snapshot.p.sensor_status.magnetometer`

Full block plus optional:

```json
"sensor_node": {
  "type": "pico2",
  "node_id": "PICO2-SENSOR-001",
  "link": "local_uart"
}
```

### `passport_snapshot.p.sensors.magnetometer` (summary)

Coarse string: `present_uncalibrated`, `present_calibrated`, `not_seen`, `not_detected`, etc.

Also: `"compass": "not_integrated"` — do **not** label as navigation compass.

### `vehicle_status.p.magnetometer`

Runtime subset (no `sensor_node`, no `calibration_state` in compact LoRa path).

When Pico 2 not seen:

```json
"magnetometer": {
  "present": false,
  "source": "pico2_i2c",
  "model": "MLX90393",
  "status": "pico2_not_seen",
  "ok": false
}
```

## LoRa compact key

CMD sends compact `mg` object over LoRa; TX Gateway expands to full NSU blocks.

## Raw stream

Disabled by default. Enable on Pico 2 only via `mag_raw_on` for bench debug.

## Samples

- `samples/pico_sensor_status_mlx90393_detected.synthetic.jsonl`
- `samples/pico_sensor_status_mlx90393_not_detected.synthetic.jsonl`
- `samples/passport_snapshot_mlx90393_pico2_*.synthetic.jsonl`
- `samples/vehicle_status_mlx90393_pico2_*.synthetic.jsonl`
