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
{"v":1,"src":"nav","dst":"cmd","t":"nav_gps","p":{"fix":3,"sats":10,"lat":55.1234567,"lon":37.1234567,"alt_m":180.5,"hdop":1.2,"speed_kmph":0.0,"course_deg":0.0}}
```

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
{"nav":true,"gps":3,"sats":10,"imu":true,"yaw":35}
```

Disconnected:

```json
{"nav":false}
```

Placed under vehicle heartbeat field `n` to keep LoRa packets compact.

## Safety

- NAV never sends actuator commands.
- Commander NavBus is receive-only for control (telemetry ingest).
- Actuator bench uses separate `/api/bench/*` over local Web UI only.
