# Safety Boundaries — NSU Gateway

**Task:** M.HELTec.GATEWAY.EXPORT_FOR_ARGO

## Allowed safe message types (NSU → TX)

These may be routed when gateway is enabled and control is not frozen:

| Type | Side effects | M17.0 send? |
|------|--------------|-------------|
| `get_links` | none | **no** (read-only phase) |
| `get_link_history` | none | **no** |
| `set_link_policy` | changes LinkManager policy | **no** |
| `set_link_config` | changes RF params | **no** |
| `ping` | LoRa TX to vehicle | **no** |
| `request_status` | LoRa query | **no** |
| `request_passport` | LoRa query | **no** |
| `request_control_block_inventory` | LoRa query (read-only inventory) | **no** |
| `request_control_status` | LoRa query (read-only status) | **no** |
| `provision_vehicle_identity` | identity NVS write on CMD only | **no** |
| `raw_test` | LoRa test payload | **no** |
| `range_test_start/stop/reset` | local TX range state | **no** |
| `command_mock` | mock LoRa forward | **no** |
| `swarm_task_mock` | mock route only | **no** |

## Rejected unsafe types

GatewayRouter rejects before LoRa send:

- `manual_control`
- `mc`
- `throttle`
- `steering`
- `arm`
- `motor`
- `servo`
- `direct_drive`
- `stop` (when classified as control)

Also rejected at gateway level (future / policy):

- `route_execute`
- `mission_start`
- `swarm_execute`
- unsafe `bind_req` via NSU (not implemented)

## Required rejection response

```json
{
  "v": 1,
  "src": "tx",
  "dst": "nsu",
  "t": "command_rejected",
  "ack": "<original.mid>",
  "ok": false,
  "reason": "control_disabled",
  "ts": 27351,
  "p": {}
}
```

Alternative reasons (planned / extended):

- `unsafe_message_type`
- `not_allowed`
- `gateway_disabled`

## Parse / protocol errors

```json
{
  "v": 1,
  "src": "tx",
  "dst": "nsu",
  "t": "error",
  "ok": false,
  "reason": "invalid_json",
  "p": {}
}
```

## M17.0 read-only guarantees

А.Р.Г.О M17.0 client MUST:

1. **Never send** motor/control/throttle/steering messages.
2. **Never send** write commands (`set_link_policy`, `set_link_config`, `ping`) until outbound phase approved.
3. **Parse and display** `command_rejected` as safety confirmation, not as error crash.
4. **Not infer** control success from any sample or UI state.

## Hardware proof

- `samples/command_rejected_manual_control.jsonl` — `mc` → `control_disabled` (**hardware**)
- `samples/command_rejected_unsafe_type.jsonl` — throttle pattern (**synthetic**, same reason)

## Frozen features (not in scope)

- TX12 / USB HID pult — frozen (`kPultRuntimeEnabled=false`)
- `manual_control` over LoRa — blocked
- Motor/servo commands — blocked
