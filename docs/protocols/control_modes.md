# Control Modes — TX Architecture (v0.3)

## Overview

TX has **two working operation modes** and several **overlay flags** that are independent of each other.

## Working operation modes

| Mode | Label | Purpose |
|------|-------|---------|
| `GATEWAY_NSU` | Шлюз НСУ | Relay commands from NSU A.R.G.O. to fleet/swarm via LoRa |
| `DIRECT_SINGLE` | Пульт одиночный | Direct control from local pult to one selected boat |

## Overlay flags (NOT operation modes)

| Flag | Description |
|------|-------------|
| `service_ap_active` | Wi-Fi AP / Web UI available |
| `safe_mode` | Safety overlay — all control blocked |
| `range_test_active` | Diagnostic overlay — control temporarily blocked |

## Control owner

Only one owner at a time:

| Value | When |
|-------|------|
| `NSU_ARGO` | GATEWAY_NSU active, not safe/range |
| `LOCAL_PULT` | DIRECT_SINGLE + bind + pult + manual enabled |
| `NONE` | safe_mode, range_test, or no control path active |

## GATEWAY_NSU (default)

**Flow:** NSU A.R.G.O. (laptop USB Serial) → TX Heltec Gateway → LoRa → BOAT-001 / fleet / swarm

- USB Type-C CDC COM port — JSON Lines uplink (`usb_serial_nsu_uplink`)
- `gateway_enabled = true`
- `control_owner = NSU_ARGO`
- Safe commands only — no manual_control / mc / throttle / steering
- Web UI cannot change `operation_mode` (read-only)
- See `docs/protocols/nsu_usb_gateway.md`

Legacy NSU-over-LoRa (`nsu_cmd`) remains stub; primary path is USB Serial.

### Switching to GATEWAY_NSU

1. Reject if `safe_mode` → `block_reason=safe_mode`
2. Stop range test if active
3. If manual control enabled → send `stop`, disable manual
4. Set mode, clear block reason

## DIRECT_SINGLE

**Flow:** Pult → TX Heltec → LoRa → selected BOAT-001

- `gateway_enabled = false`
- `direct_single_enabled = true`
- `control_owner = LOCAL_PULT` (when manual enabled)
- NSU control commands blocked
- Swarm routing disabled

### Prerequisites

| Check | block_reason if failed |
|-------|------------------------|
| Vehicle selected | `no_selected_vehicle` |
| Vehicle online | `selected_vehicle_offline` |
| Bind complete | `bind_required` |
| Pult connected | `pult_not_connected` |

Mode can be entered in "prep" state with block_reason set; manual control stays disabled until all checks pass.

### Bind

- Fleet visibility works **without** bind
- Bind required only for manual control in DIRECT_SINGLE
- Select boat via Web UI → `POST /api/vehicle/select`
- Bind via `POST /api/bind`

## Service AP / Web UI

AP is **independent** of operation mode:

```
service_ap_active=true + operation_mode=GATEWAY_NSU   ✓ normal
service_ap_active=true + operation_mode=DIRECT_SINGLE ✓ normal (boat selection)
```

AP ON does **not** set `operation_mode=SERVICE`.

## Safe mode

Overlay — not an operation mode.

When active:
- `manual_control_enabled=false`
- `gateway_enabled=false`
- `direct_single_enabled=false`
- `control_owner=NONE`
- `range_test_active=false`
- AP enabled
- OLED: SAFE MODE / CONTROL BLOCKED

Exit via `POST /api/safe-mode/clear` — control is **not** auto-enabled.

## Range test

Diagnostic overlay — not an operation mode.

When active:
- Control paths blocked (`block_reason=range_test_active`)
- `operation_mode` unchanged
- Stopping range test does not auto-enable control

## NSU vs pult exclusivity

| Active mode | NSU control | Local pult |
|-------------|-------------|------------|
| GATEWAY_NSU | allowed | blocked |
| DIRECT_SINGLE | blocked | allowed (after bind) |

Check via `GET /api/control-routing`.

## API

### GET /api/mode

```json
{
  "operation_mode": "GATEWAY_NSU",
  "operation_mode_label": "Шлюз НСУ",
  "service_ap_active": true,
  "safe_mode": false,
  "range_test_active": false,
  "gateway_enabled": true,
  "direct_single_enabled": false,
  "manual_control_enabled": false,
  "control_owner": "NSU_ARGO",
  "selected_vehicle_id": "",
  "bind_state": "UNBOUND",
  "block_reason": "none"
}
```

### POST /api/mode

```json
{"mode": "GATEWAY_NSU"}
{"mode": "DIRECT_SINGLE"}
```

Legacy aliases accepted: `GATEWAY`, `SINGLE`.

### GET /api/control-routing

```json
{
  "control_owner": "NSU_ARGO",
  "gateway_accepts_nsu_commands": true,
  "direct_pult_accepts_input": false,
  "selected_vehicle_id": "",
  "fleet_routing_enabled": true,
  "swarm_routing_enabled": true,
  "manual_control_allowed": false,
  "block_reason": "none",
  "nsu_control_status": "allowed"
}
```

### Other endpoints

| Endpoint | Purpose |
|----------|---------|
| `POST /api/vehicle/select` | Select boat for DIRECT_SINGLE |
| `POST /api/pult/connected` | Mock pult connection (dev/test) |
| `POST /api/safe-mode` | Enter safe mode overlay |
| `POST /api/safe-mode/clear` | Exit safe mode |

## OLED (TX)

| State | Display |
|-------|---------|
| GATEWAY_NSU | MODE: GATEWAY, NSU: OK/NO, Fleet: N, AP: ON/OFF |
| DIRECT_SINGLE | MODE: SINGLE, Boat: ID, Bind: OK/NO, Pult: OK/NO |
| safe_mode | SAFE MODE, CONTROL BLOCKED, AP: ON/OFF |
| range_test | RANGE TEST overlay screen |

OLED shows `operation_mode`, not AP/SERVICE.
