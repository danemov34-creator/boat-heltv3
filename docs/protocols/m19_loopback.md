# M19.0 SAFE Loopback (echo only)

**Physical output remains disabled.** No motor / ESC / servo / PWM / RC override / arm / disarm.

Compile flag: `-DM19_LOOPBACK_ENABLED=true` on TX Gateway (`transmitter/platformio.ini` → `heltec_tx`) and Commander (`commander/platformio.ini` → `heltec_cmd` / `heltec_cmd_002`). Default when unset: `false`.

## Files changed

| Path | Change |
|------|--------|
| `common/argo_common/include/m19_loopback.h` | Flag + NSU/LoRa type constants + UI banner |
| `common/argo_common/include/protocol_types.h` | RU labels for loopback types |
| `transmitter/platformio.ini` | `-DM19_LOOPBACK_ENABLED=true` on TX + usbhid envs |
| `commander/platformio.ini` | `-DM19_LOOPBACK_ENABLED=true` on base CMD env (inherited by `heltec_cmd_002`) |
| `commander/src/control_inventory.cpp` | Inventory flags `m19_loopback_enabled` / `physical_output_enabled=false` |
| `transmitter/src/gateway_router.cpp` | Allowlist + LoRa map + USB forward for loopback only |
| `transmitter/src/app.cpp` | Forward `lb_*` replies; status JSON + `gateway_hello` caps |
| `transmitter/data/app.js` | Web UI banner when compiled in |
| `commander/include/app.h` | Loopback handler declarations |
| `commander/src/app.cpp` | Accept loopback; ack/echo; log; never actuators |
| `commander/data/app.js` | Web UI banner when compiled in |
| `docs/protocols/nsu_usb_gateway.md` | Note M19.0 loopback exception |
| `docs/protocols/m19_loopback.md` | This contract |

## Message format contract (ARGO `HardwareLoopbackControlAdapter`)

Framing: **JSON Lines** over USB CDC (NSU ↔ TX), then compact JSON over LoRa (TX ↔ CMD). Envelope:

```json
{"v":1,"src":"nsu","dst":"<vehicle_id>","t":"<type>","mid":"<id>","ts":123,"p":{}}
```

Replies set `ack` to the request `mid` and `ok:true`. Payload always includes `physical_output_enabled:false` and `loopback:true`.

### 1. `control_loopback_ping` → `control_loopback_pong`

| Hop | `t` |
|-----|-----|
| NSU → TX | `control_loopback_ping` |
| TX → CMD (LoRa) | `lb_ping` (`ack` = NSU `mid`) |
| CMD → TX (LoRa) | `lb_pong` |
| TX → NSU | `control_loopback_pong` |

Request `p` (optional): any opaque fields (e.g. `intent_id`, `operator_session_id`). Echoed back in reply `p`.

### 2. `control_loopback_intent_echo` (request + echoed reply)

| Hop | `t` |
|-----|-----|
| NSU → TX | `control_loopback_intent_echo` |
| TX → CMD | `lb_intent` |
| CMD → TX | `lb_iecho` |
| TX → NSU | `control_loopback_intent_echo` (`ok`, `p.echoed=true`) |

Suggested request `p`:

```json
{
  "intent_id": "…",
  "axis_primary": 0.0,
  "axis_secondary": 0.0,
  "mode": "loopback",
  "source": "joystick",
  "neutral_requested": false,
  "deadman_active": true
}
```

Axes stay under `p.*` only. Firmware **must not** map them to `mc` / MAVLink MANUAL_CONTROL / PWM.

### 3. `control_neutral_echo` (request + echoed reply)

| Hop | `t` |
|-----|-----|
| NSU → TX | `control_neutral_echo` |
| TX → CMD | `lb_neut` |
| CMD → TX | `lb_necho` |
| TX → NSU | `control_neutral_echo` (`ok`, `p.neutral=true`) |

Reply forces `p.axis_primary=0`, `p.axis_secondary=0`. No actuator call.

## Explicit non-goals

- No `manual_control` / `mc` enablement from this path
- No bench motor/rudder API
- No ARM/DISARM, RC override, set_servo, DO_MOTOR_TEST
