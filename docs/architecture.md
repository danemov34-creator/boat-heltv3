# Architecture — ARGO Heltec LoRa v0.3

## Overview

Two PlatformIO projects share `common/argo_common`:

- **transmitter/** — TX: NSU gateway, direct single control, fleet, bind
- **commander/** — CMD: heartbeat, pong, mc receiver, rng_ack, failsafe (mock only)

## TX operation modes (working modes only)

| Mode | Label | Purpose |
|------|-------|---------|
| `GATEWAY_NSU` | Шлюз НСУ | NSU → TX → LoRa → fleet/swarm |
| `DIRECT_SINGLE` | Пульт одиночный | Pult → TX → LoRa → selected boat |

## Overlays (NOT operation modes)

| Overlay | Purpose |
|---------|---------|
| `service_ap_active` | Web UI / Wi-Fi AP |
| `safe_mode` | Safety block on all control |
| `range_test_active` | Diagnostic distance test |

**AP active ≠ operation mode.** AP ON with GATEWAY_NSU is normal.

## Control routing

| Mode | control_owner | NSU commands | Local pult |
|------|---------------|--------------|------------|
| GATEWAY_NSU | NSU_ARGO | allowed | blocked |
| DIRECT_SINGLE | LOCAL_PULT* | blocked | allowed after bind |

*Only when manual control enabled and all prerequisites met.

## Shared modules

See [control_modes.md](protocols/control_modes.md) for full TX mode specification.

## Data flow

```
NSU A.R.G.O. ──► TX (GATEWAY_NSU) ──LoRa──► fleet / swarm
Pult ──► TX (DIRECT_SINGLE) ──LoRa──► BOAT-001
TX ◄──veh_hb── CMD
TX ──mc──► CMD (DIRECT_SINGLE, mock)
```
