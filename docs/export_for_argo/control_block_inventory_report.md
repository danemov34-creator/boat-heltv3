# Control Block Inventory Report — M.HELTec.CONTROL.INVENTORY.0

**Date:** 2026-07-15  
**Repo:** `C:\Users\Home\Desktop\boat-heltec`  
**Firmware:** `0.3.0-heltec` (CMD/TX)

## Verdict

**READY_WITH_FOLLOWUPS**

Full static inventory is ready for А.Р.Г.О Test Polygon import. Live LoRa hardware sample of `control_block_inventory` still pending a capture run after flashing Gateway+CMD. No runtime control was enabled.

## 1. Board that controls rudder/motor

**SpeedyBee F405 V3 (ArduPilot)** owns physical ESC + rudder servo.  
**Heltec Commander** is `flight_controller_bridge` + local bench MAVLink only.  
NAV WROOM / TX Gateway do **not** drive actuators.

## 2. Physical outputs

| Output | Path |
|--------|------|
| Rudder | ArduPilot servo out via `MAV_CMD_DO_SET_SERVO` (bench default instance **1**) |
| Motor | ArduPilot motor via `MAV_CMD_DO_MOTOR_TEST` (bench default motor **1**) |
| Heltec PWM GPIO | **not used** |

**Follow-up:** confirm real `SERVO_FUNCTION` / motor index on the boat FC.

## 3. Throttle channel

- `channel_id`: **throttle**
- `signal_type`: percent (`normalized_percent`)
- Bench hard max **10%**, duration ≤ **3000 ms**, safe **0**
- Runtime ARGO throttle: **disabled**

## 4. Steering channel

- `channel_id`: **steering**
- `signal_type`: `pwm_us`
- Hard **1300..1700**, neutral/safe **1500**, dry **1400..1600**
- Runtime ARGO steering: **disabled**

## 5. Arm/disarm model

- Read from FC HEARTBEAT `base_mode` armed bit
- Source: `flight_controller`
- ARM/DISARM **commands not implemented** (must remain rejected)
- `required_before_motor`: true (policy); Heltec bench does not currently enforce armed=true

## 6. Failsafe model

- `control_allowed_default`: **false**
- TX lost 3000 ms → `tx_lost_failsafe`
- Mock mc timeout 1500 ms (local counters only)
- Desired failsafe actions: stop motor + neutral rudder
- E-stop hardware: **not_available**

## 7. Min / neutral / max / safe

| Channel | min | neutral | max | safe |
|---------|-----|---------|-----|------|
| steering | 1300 | 1500 | 1700 | 1500 |
| throttle | 0% | 0% | 100% (policy) | 0% |

## 8. Dry test limits

| Channel | dry_min | dry_max |
|---------|---------|---------|
| steering | 1400 | 1600 |
| throttle | 0% | 10% (UI default 5%) |

Confirms: `RUDDER_BENCH_NO_HANDS`, `MOTOR_BENCH_PROP_REMOVED`.

## 9. Telemetry confirmation fields

Available: `control_block_online`, `armed_state`, `battery_*`, `link_health_score`, partial `failsafe_state`.  
not_available / planned: estop, continuous rudder/throttle feedback, motor_enabled flags.  
See `control_block_inventory.json` → `control_status_telemetry`.

## 10. Joystick mapping recommendation

Xbox preview-only: RT throttle, LX steering, Start+A arm, Back+B disarm, deadzone 0.08, deadman LB. Not wired.

## 11. Read-only message types

| NSU → BOAT | BOAT → NSU |
|------------|------------|
| `request_control_block_inventory` | `control_block_inventory` |
| `request_control_status` | `control_status_snapshot` |

Also local Web: `GET /api/control/inventory`, `GET /api/control/status`.

## 12. Samples

- `samples/control_block_inventory.synthetic.jsonl`
- `samples/control_block_inventory.hardware.jsonl` (pending live capture)
- `samples/control_status_snapshot.hardware.jsonl` (synthetic/partial example)

## 13. Build result

| Env | Result |
|-----|--------|
| `commander` / `heltec_cmd` | SUCCESS |
| `transmitter` / `heltec_tx` | SUCCESS |
| `navigation/esp32_troyka_imu` | SUCCESS |

## 14. Blockers / follow-ups

1. Capture live `*.hardware.jsonl` after flashing Gateway+CMD with LoRa up.
2. Pin ArduPilot SERVO_FUNCTION / MOTOR index for production mapping.
3. Decide whether M19 requires FC armed gate in Heltec firmware before motor commands.
4. E-stop hardware still absent.

## 15. ARGO import readiness

**READY_WITH_FOLLOWUPS**

Import: `control_block_inventory.json` + markdown + draft M19 contract. Runtime control remains off.

## Safety confirmation

- no runtime control enabled  
- no motor/servo/throttle/steering command sent during this task  
- no arm/disarm command sent  
- no bind runtime / mission / swarm / range_test enabled by this task  
- read-only inventory only  
- unsafe commands still rejected (`mc`, `manual_control`, etc.)
