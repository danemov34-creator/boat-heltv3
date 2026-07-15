# Control Block Inventory — А.Р.Г.О Test Polygon / Future M19

**Task:** M.HELTec.CONTROL.INVENTORY.0  
**Machine-readable:** [`control_block_inventory.json`](control_block_inventory.json)  
**Firmware:** `0.3.0-heltec` (CMD + TX)

## Safety statement (this stage)

- **No** runtime control from А.Р.Г.О / NSU / LoRa.
- **No** ARM/DISARM commands from Heltec.
- **No** continuous throttle/steering pipeline.
- Local **Bench Test** on Commander Web UI exists for dry MAVLink tests only (typed confirm).
- Inventory + read-only status messages only.

## A. Who controls motion

| Board | Role | Actuators? |
|-------|------|------------|
| **SpeedyBee F405 V3 (ArduPilot)** | `actuator_controller` / ESC+servo owner | **Yes** — physical motor/rudder |
| **Heltec Commander** | `commander` + `flight_controller_bridge` | Bench-only MAVLink `COMMAND_LONG` |
| **Heltec TX Gateway** | gateway to NSU | No |
| **ESP32 WROOM NAV** | navigation telemetry | No |

### Bridge wiring (CMD ↔ FC)

| Signal | Pin / port |
|--------|------------|
| CMD TX | GPIO20 → SpeedyBee R3 |
| CMD RX | GPIO19 ← SpeedyBee T3 |
| Baud | 57600 MAVLink2 |
| FC | `SERIAL3_PROTOCOL=2`, `SERIAL3_BAUD=57` |

### Connection topology

```
NSU А.Р.Г.О
  ↔ USB JSON Lines → Heltec TX (gateway)
  ↔ LoRa → Heltec CMD
  ↔ UART MAVLink2 → SpeedyBee / ArduPilot → ESC + rudder servo

NAV WROOM → NavBus UART → CMD (telemetry only)
```

## B. End effectors

| Device | Status |
|--------|--------|
| `rudder_servo` | Present (FC output; channel mapping **not** pinned in repo) |
| `motor_esc` | Present (FC motor output) |
| relay / power switch | not_available |
| emergency stop input | not_available (operator kill switch checklist only) |
| buzzer / LED | partial (CMD UI indicators; not actuator status) |

## C. Interfaces used for control

| Interface | Used for actuators today? |
|-----------|---------------------------|
| **MAVLink2** | Yes — telemetry + bench DO_SET_SERVO / DO_MOTOR_TEST |
| UART | Yes — FC bridge |
| PWM | Yes — **on FC**, not from Heltec GPIO |
| LoRa | Telemetry / rejected control |
| I2C / CAN / GPIO control | No |

## Control channels (summary)

See JSON `control_channels[]` for full fields.

| channel_id | physical_output (today) | signal | neutral / safe | dry limits |
|------------|-------------------------|--------|----------------|------------|
| steering | MAV `DO_SET_SERVO` default instance **1** | pwm_us | 1500 | 1400..1600 (hard 1300..1700) |
| throttle | MAV `DO_MOTOR_TEST` default motor **1** | percent | 0 | 0..10% (default 5%, ≤3 s) |
| arm | HEARTBEAT armed bit | boolean read-only | disarmed preferred | command not implemented |
| disarm | HEARTBEAT armed bit | boolean read-only | — | command not implemented |
| stop | mock LoRa stop / local bench kill | safety | stop | local kill only |

## Arming

- **Source:** flight controller  
- **Read:** MAVLink HEARTBEAT `base_mode & 128`  
- **States:** armed / disarmed / unknown (FC disconnect > 3000 ms)  
- **required_before_motor:** true (policy for M19); Heltec bench does **not** currently gate on armed  
- **ARM/DISARM commands:** not implemented and must stay rejected for NSU

## Safety / failsafe (policy for M19 + current behavior)

| Item | Value |
|------|-------|
| `control_allowed_default` | **false** |
| Operator confirm | required |
| Passport assigned | required for future M19 |
| Known resume | required for future M19 |
| Min link health (planned gate) | 30 |
| Command timeout | 1500 ms (mock mc) |
| TX lost | 3000 ms → `tx_lost_failsafe` |
| On timeout / link loss (desired) | stop motor + neutral rudder |
| E-stop hardware | not_available |
| Manual override | false |

## Telemetry confirmation

| Field | Status |
|-------|--------|
| control_block_online | available (`fc.connected`) |
| armed_state | available |
| failsafe_state | partial (`tx_lost_failsafe`) |
| battery_voltage/current | available from FC |
| link_health_score | available |
| rudder/throttle current PWM | not_available |
| estop_state | not_available |
| motor_enabled / rudder_enabled | planned |

## Joystick mapping recommendation (preview-only)

- Throttle: **right_trigger**  
- Steering: **left_stick_x**  
- Arm: **Start+A** / Disarm: **Back+B**  
- Deadzone **0.08**, linear curves  
- Deadman: **LB** required  

Do **not** wire to actuators until M19.

## Read-only messages

| Direction | Type |
|-----------|------|
| NSU → BOAT | `request_control_block_inventory`, `request_control_status` |
| BOAT → NSU | `control_block_inventory`, `control_status_snapshot` |

These return description/status only — no motion.

Draft command contract (disabled): [`control_command_contract_draft.md`](control_command_contract_draft.md).
