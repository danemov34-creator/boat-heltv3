# NavBus WROOM protocol (`navbus_json_lines_v0`)

UART JSON Lines @ **115200**, newline-terminated, max line **512** bytes.

Envelope:

```json
{"v":1,"src":"nav","dst":"cmd","t":"<type>","mid":"nav-001","ts":123456,"p":{}}
```

## Messages (NAV → CMD)

### `nav_hb`

```json
{"v":1,"src":"nav","dst":"cmd","t":"nav_hb","mid":"nav-001","ts":123456,"p":{"nav_id":"NAV-WROOM-001","vehicle_id":"BOAT-001","ok":true,"uptime_ms":123456}}
```

Commander: heartbeat age timeout **3000 ms** → `connected=false`.

### `nav_gps`

```json
{"v":1,"src":"nav","dst":"cmd","t":"nav_gps","seq":42,"ts":123456,"p":{"fix":3,"has_fix":true,"valid_location":true,"sats":10,"lat":55.1234567,"lon":37.1234567,"alt_m":180.5,"hdop":1.2,"speed_kmph":0.0,"course_deg":0.0,"age_ms":120,"uptime_ms":123456}}
```

`fix` and `sats` are always explicit. `lat`/`lon` are present only when
`has_fix=true` and `valid_location=true`; a no-fix update must not send `0/0`.
Commander retains `seq`, source uptime, and accumulated sample age. A connected
NavBus valid fix is preferred for `nav_snap`; local GPS UART and FC MAVLink
remain valid-fix fallbacks.

The compact `nav_snap` uses `q`, `u`, and `a` for source sequence, source
uptime, and age. TX expands these to `sequence`, `source_uptime_ms`, and
`age_ms` in `navigation_snapshot`.

### `nav_imu`

```json
{"v":1,"src":"nav","dst":"cmd","t":"nav_imu","p":{"roll_deg":0.1,"pitch_deg":-0.2,"yaw_deg":35.0,"ax":0.01,"ay":0.02,"az":9.80,"gx":0.0,"gy":0.0,"gz":0.0}}
```

WROOM v0.5: full Troyka 10-DOF IMU — LIS331DLH accel + I3G4250D gyro + LIS3MDL mag;
complementary filter for roll/pitch/yaw. Units: `ax/ay/az` m/s², `gx/gy/gz` deg/s.

### `nav_status`

```json
{"v":1,"src":"nav","dst":"cmd","t":"nav_status","p":{"gps_ok":true,"imu_ok":true,"ultrasonic_ok":false,"sensors_ok":true}}
```

JSRT / AJ-SR04M not required for NavBus acceptance.

## Compact LoRa heartbeat (CMD → TX)

Connected:

```json
{"nav":true,"gps":3,"f":true,"sats":10,"q":42,"u":123456,"a":120,"imu":true}
```

Disconnected:

```json
{"nav":false}
```

Placed under vehicle heartbeat field `n` to keep LoRa packets compact.
`f` is explicit fix validity; `q`, `u`, and `a` retain GPS source sequence,
source uptime, and sample age through TX `vehicle_seen` forwarding. `nav=true`
identifies NavBus as the compact source. Yaw remains in the lower-rate
`nav_snap` so the heartbeat stays within the 220-byte LoRa packet limit.

## Safety

- NAV never sends actuator commands.
- Commander NavBus is receive-only for control (telemetry ingest).
- Actuator bench uses separate `/api/bench/*` over local Web UI only.
