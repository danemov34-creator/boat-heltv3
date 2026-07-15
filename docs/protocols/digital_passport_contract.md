# Digital Passport Contract (M.HELTec.PASSPORT.1 / GPS.1 / MLX90393.1)

**Scope:** Safe identity/status snapshot from CMD/BOAT to NSU via TX Gateway.

## Principles

- **NSU (А.Р.Г.О)** is the source of truth for `vehicle_id`.
- **`hardware_uid`** is an immutable device fingerprint (`esp32-<MAC>`).
- **`vehicle_id`** is assigned by operator through NSU provisioning.
- Passport carries **no control tokens** and **no motor/servo commands**.
- GPS UART telemetry is **read-only status** — no navigation, routes, or raw NMEA stream by default.

## Message: `passport_snapshot`

Direction: BOAT/CMD → NSU (via LoRa → TX USB)

| Field | Description |
|-------|-------------|
| `p.schema_version` | Passport schema (currently `1`) |
| `p.vehicle_id` | `BOAT-001` or `null` if UNASSIGNED |
| `p.identity_state` | `UNASSIGNED` / `ASSIGNED` / `CONFLICT` / `LOCKED` |
| `p.hardware_uid` | Stable ESP32 fingerprint |
| `p.controller` | Commander firmware + FC detection |
| `p.capabilities` | Feature flags (passport=true, manual_control=false) |
| `p.safety` | All control flags false |
| `p.sensor_status.gps` | NEO-M8N UART GPS runtime block (see below) |
| `p.sensors.gps` | Coarse summary string (`present_no_fix`, `present_fix`, …) |
| `p.sensor_status.magnetometer` | MLX90393 via Pico 2 (see magnetic_sensor_contract.md) |
| `p.sensors.magnetometer` | Coarse summary (`present_uncalibrated`, `not_seen`, …) |
| `p.sensors.compass` | Always `"not_integrated"` for MLX90393 path |

### GPS block (`p.sensor_status.gps`)

| Field | Type | Description |
|-------|------|-------------|
| `present` | bool | GPS UART module configured |
| `source` | string | `"uart"` |
| `ok` | bool | Recent NMEA bytes received |
| `has_fix` | bool | Valid location fix |
| `status` | string | `ok_fix` / `no_fix` / `stale` / `no_data` / `checksum_error` |
| `sats` | int | Visible satellites |
| `hdop` | float \| null | HDOP when reported |
| `lat` / `lon` | float \| null | **null when `has_fix=false`** — never export 0/0 as coordinates |
| `altitude_m` | float \| null | Meters AMSL when fix |
| `speed_mps` | float \| null | Ground speed m/s when fix |
| `course_deg` | float \| null | Course degrees when fix |
| `age_ms` | int | Age of last GPS update |
| `rx_bytes` | int | Total UART bytes received |
| `sentences` | int | NMEA sentences seen |
| `checksum_fail` | int | Failed checksum count |
| `raw_nmea_available` | bool | Raw NMEA available via local diagnostic only |

LoRa compact field: `gu` object (expanded by TX Gateway).

Samples: `samples/passport_snapshot_gps_no_fix.hardware.jsonl`, `samples/passport_snapshot_gps_fix.synthetic.jsonl`

## Message: `vehicle_status`

Runtime status includes optional `p.gps` subset: `ok`, `has_fix`, `sats`, `hdop`, `lat`, `lon`, `age_ms`, `checksum_fail`.

Samples: `samples/vehicle_status_gps_no_fix.hardware.jsonl`, `samples/vehicle_status_gps_fix.synthetic.jsonl`

### Magnetometer block (`p.sensor_status.magnetometer`)

MLX90393 on Pico 2 → UART → CMD. **Not** used for heading or control.

| Field | Type | Description |
|-------|------|-------------|
| `present` | bool | Sensor detected on Pico I2C |
| `source` | string | `"pico2_i2c"` |
| `model` / `module` | string | `"MLX90393"` / `"CJMCU-90393"` |
| `ok` | bool | Healthy last read |
| `status` | string | `ok` / `not_detected` / `stale` / `pico2_not_seen` / … |
| `x_uT`, `y_uT`, `z_uT` | float | Field µT |
| `magnitude_uT` | float | Vector magnitude |
| `temperature_c` | float | Die temperature |
| `used_for_heading` | bool | Always **false** |
| `used_for_control` | bool | Always **false** |
| `sensor_node` | object | `{type:"pico2", node_id, link:"local_uart"}` |

LoRa compact field: `mg` object (expanded by TX Gateway).

Runtime: `vehicle_status.p.magnetometer` (subset).

Samples: `samples/passport_snapshot_mlx90393_pico2_*.synthetic.jsonl`, `samples/vehicle_status_mlx90393_pico2_*.synthetic.jsonl`

## Request: `request_passport`

NSU → device. Response: `passport_snapshot` with `ack=<mid>`.

## Related

- `docs/protocols/identity_provisioning_contract.md`
- `docs/protocols/magnetic_sensor_contract.md`
- `docs/protocols/pico2_sensor_node_contract.md`
- `docs/export_for_argo/digital_passport_contract.md`
