# Test plan — Bench actuator dry test (Commander → ArduPilot)

## Scope

Local **dry** motor/rudder test only:

- Source: Commander **Web UI → Bench Test** (or `/api/bench/*`)
- Path: Commander MAVLink → ArduPilot (SpeedyBee)
- **Not** via LoRa, NSU, NAV, or TX12/pult
- **No** autonomy / mission start / arm-from-UI / mode change

## Compile flag

`ARGO_BENCH_ACTUATOR_TEST_ENABLED=1` (default in `heltec_cmd` builds).

## Safety checklist (physical)

1. Propeller **removed**.
2. Hull **fixed**.
3. Nobody near motor/rudder.
4. Power can be killed instantly.
5. FC connected over MAVLink (`GET /api/fc/status` → `connected=true`).
6. ArduPilot not in autonomous mission.
7. Battery/ESC powered only when ready.

## Confirm strings

| Action | `confirm` |
|--------|-----------|
| Rudder | `RUDDER_BENCH_NO_HANDS` |
| Motor | `MOTOR_BENCH_PROP_REMOVED` |

## Limits

| Limit | Value |
|-------|-------|
| Motor throttle default UI | 5% |
| Motor throttle hard max | 10% |
| Motor duration max | 3000 ms |
| Rudder soft / UI | 1400..1600 |
| Rudder hard | 1300..1700 |
| Rudder trim return | 1500 |

## MAVLink

- Rudder: `COMMAND_LONG` / `MAV_CMD_DO_SET_SERVO` (183)
- Motor: `COMMAND_LONG` / `MAV_CMD_DO_MOTOR_TEST` (209)
- On ACK denied: show `autopilot_denied` — **do not** auto-change SERVO_FUNCTION / params

## Procedure

### Rudder

1. Web UI → **Bench Test** → tick all safety checkboxes.
2. Rudder center → left small → center → right small → center.
3. Confirm movement direction.
4. Press **KILL** if needed.

### Motor

1. Prop removed.
2. Motor 5% 1s → brief spin.
3. **KILL** → stop/neutral.
4. If denied, note reason; do not raise power.

## API

- `GET /api/bench/status`
- `POST /api/bench/rudder-test`
- `POST /api/bench/motor-test`
- `POST /api/bench/kill`

## Logs

- `bench_rudder_requested`
- `bench_motor_requested`
- `bench_command_ack` / `bench_command_denied`
- `bench_kill`
