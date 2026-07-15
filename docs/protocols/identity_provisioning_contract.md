# Identity Provisioning Contract (M.HELTec.PASSPORT.1)

## Provision command: `provision_vehicle_identity`

NSU → CMD (via TX LoRa). **Identity-only** — no control payload.

### Acceptance rules

1. `p.hardware_uid` matches local UID
2. `p.vehicle_id` passes format validation (`BOAT-001`, etc.)
3. `identity_state == UNASSIGNED` OR `p.operator_override == true`
4. No forbidden control keys in payload
5. Writes **only** identity fields to NVS

### Ack: `vehicle_identity_ack`

| `ok` | `reason` examples |
|------|-------------------|
| true | — |
| false | `hardware_uid_mismatch`, `vehicle_id_invalid`, `already_assigned`, `storage_error`, `unsafe_payload` |

After success CMD sends `passport_snapshot` with new `vehicle_id`.

## Vehicle ID format

`PREFIX-NNN` — uppercase, prefixes: `BOAT`, `ROVER`, `DRONE`, `GATEWAY`, `PAYLOAD`.

`display_name` may contain Cyrillic; `vehicle_id` must not.

## Persistence

NVS namespace: `argo_cmd_identity`. Survives reboot.

No remote identity reset in normal NSU UI (this task).

## Safety

Forbidden via gateway: `manual_control`, `mc`, `motor`, `servo`, `route_execute`, `mission_start`, `swarm_execute`.

`provision_vehicle_identity` is **not** control — identity provisioning only.
