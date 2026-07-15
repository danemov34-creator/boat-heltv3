# Control Command Contract — DRAFT (M19 future)

**Status:** DRAFT ONLY  
**Task context:** M.HELTec.CONTROL.INVENTORY.0  
**Activation:** **disabled until M19**

## Hard rules (current firmware)

- All messages below are **not** accepted as runtime control.
- Gateway / Commander must continue to reject or ignore actuator execution paths.
- This document is for А.Р.Г.О Test Polygon planning + Xbox mapping preview only.

## Shared requirements (every future control message)

Must all be true before any limited command is accepted (M19):

1. Operator confirmation / deadman  
2. Passport assigned (`vehicle_id` known)  
3. Known vehicle resume from prior session table  
4. Explicit `control_owner` granted to session  
5. Watchdog alive (`command_timeout_ms`)  
6. Dry bench confirmation completed for vehicle profile  
7. Link health ≥ configured minimum  
8. `control_enabled` flag compiled / provisioned for that vehicle  

Until then: `command_rejected` / `reason=control_disabled`.

## Draft messages (do not activate)

### `control_session_request` (NSU → BOAT)

Request exclusive control session. Payload draft: `vehicle_id`, `operator_id`, `preview_only`, `confirm_token`.

### `control_session_ack` (BOAT → NSU)

Ack with `ok`, `session_id`, `expires_ms`, `limits` (dry max throttle/rudder), `reason`.

### `control_input_preview` (NSU → BOAT)

Preview-only axes (no actuators). BOAT may echo values into `control_status_snapshot` targets for UI.

### `control_command_limited` (NSU → BOAT)

Bounded command within inventory dry/safe limits after session grant.  
**Not implemented. Must not run today.**

### `control_stop` (NSU → BOAT)

Immediate stop: motor safe + rudder neutral (+ disarm policy TBD).

### `control_session_release` (NSU → BOAT)

Release owner; return to failsafe-safe idle.

## Explicit non-goals for Inventory.0

- No outbound limited commands from tools  
- No LoRa `mc` enablement  
- No ARM/DISARM from NSU  
- No mission / swarm execute  
- No bind runtime via NSU for control ownership
