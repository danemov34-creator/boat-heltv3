# Persistent Bind — TX ↔ CMD

Task: **TX.CMD.BIND.2**

## Overview

Bind is performed once and stored in NVS on both TX and CMD. After reboot, bind restores automatically via persisted record + vehicle heartbeat — no automatic `bind_req` spam.

## First bind flow

1. CMD sends `veh_hb` → TX fleet registry
2. Operator selects boat and presses **Bind**
3. TX sends `bind_req` over LoRa
4. CMD validates (reject if `already_bound` to other TX)
5. CMD replies `bind_ack` with token (once, not logged in UI)
6. Both sides save NVS record
7. State: **BOUND**

## LoRa messages

| Type | Direction | Fields |
|------|-----------|--------|
| `bind_req` | TX→CMD | `tx`, `vid`, `nid`, `epoch` |
| `bind_ack` | CMD→TX | `ok`, `reason`, `vid`, `epoch`, `token` (bind only) |
| `unbind_req` | TX→CMD | `tx`, `vid`, `tref` (token ref, not full token) |
| `unbind_ack` | CMD→TX | `ok`, `reason` |
| `veh_hb` | CMD→TX | `vid`, `nid`, `bind`, `btx`, `bep`, `safe` |

## TX runtime states

| State | Meaning |
|-------|---------|
| UNBOUND | No persisted record |
| STALE | Persisted bind loaded, waiting target heartbeat |
| BIND_REQUESTED | bind_req sent, waiting bind_ack |
| BOUND | Active bind + heartbeat OK |
| RESTORED_BOUND | Restored after reboot without new bind_req |
| LOST | Persisted bind kept, vehicle heartbeat timeout |
| FAILED | Mismatch / cmd_not_bound / token error |

**LOST ≠ UNBOUND** — persisted record remains until Unbind.

## NVS storage

- TX namespace: `argo_tx_bind`
- CMD namespace: `argo_cmd_bind`
- Full token stored in NVS only
- API/UI/OLED expose `token_ref` (8-char preview) or `token_status`

## Unbind

- **TX Unbind:** sends `unbind_req`, clears TX NVS, CMD clears on valid token
- **CMD local unbind:** Web UI `/api/unbind` on CMD — TX detects `cmd_unbound_local` on next hb
- **TX local clear:** `/api/bind/clear-local` — TX only; warns CMD may stay bound

## Separate from pult

Bind restore does not enable control. `pult_not_connected`, `detection_phase_only`, `safe_mode`, `range_test` still block.

## Bench bypass

`kAllowUnboundDirectSingleMock=true` allows unbound bench only when **no persisted bind** exists.
