# M.HELTec.GATEWAY.LINKMANAGER.1 — Hardware Acceptance Report (Run #2)

**Date:** 2026-07-12 (repeat run)  
**Firmware:** `0.3.0-heltec`  
**Log:** `docs/testing/acceptance_run_log.txt`

---

## Setup

| Device | COM | MAC |
|--------|-----|-----|
| **TX Gateway** | **COM6** | `70:af:09:d6:55:d8` |
| **CMD (BOAT-001)** | **COM33** | `70:af:09:d4:70:c4` |

Both boards flashed: `heltec_tx` + LittleFS (COM6), `heltec_cmd` + LittleFS (COM33).

---

## Results summary

| Check | Run #1 | Run #2 |
|-------|--------|--------|
| TX build/upload | PASS | **PASS** |
| CMD build/upload | SKIP | **PASS** (COM33) |
| get_links / links_snapshot | PASS | **PASS** |
| AUTO → lora_heltec | PASS | **PASS** |
| MANUAL policy | FAIL | **FAIL** (bug: `p.mode` not applied) |
| ping → pong | FAIL | **FAIL** (LoRa alive, no explicit pong) |
| RSSI/SNR on link | FAIL | **PASS** (RSSI -3, SNR 13, health 100) |
| set-power 17 | FAIL | **FAIL** (bug: `p.link` empty) |
| stub config reject | PARTIAL | **PARTIAL** (`unknown_target`) |
| link_history | PASS | **PASS** (samples with RSSI/SNR) |
| unsafe mc rejected | PASS | **PASS** |
| reconnect get_links | PASS | **PASS** (RTS reset on reopen) |
| LoRa TX↔CMD | FAIL | **PASS** (`vehicle_seen`, heartbeats) |

**Recommendation:** **ACCEPT_WITH_FOLLOWUPS**

---

## Run #2 highlights

### LoRa path works
- `vehicle_seen` for `BOAT-001` forwarded to NSU serial
- `get_links`: `lora_heltec` health=**100**, rssi=**-3**, snr=**13**, loss=**0%**
- `link_history` samples include real RSSI/SNR

### Still failing
1. **`set_link_policy` / `set_link_config`** — nested `p.*` fields not read (`mode` stays AUTO, `link=""`)
2. **Explicit ping→pong** — ping routed but no `t:pong` on COM within 20s (heartbeats work)
3. **Web UI / OLED** — not verified (AP off)

---

## JSON samples (updated)

All in `docs/testing/samples/`:

| File | Run #2 status |
|------|---------------|
| `links_snapshot_real.jsonl` | Updated |
| `link_policy_ack_manual_lora.jsonl` | Bug reproduced |
| `ping_pong_lora_real.jsonl` | No pong; vehicle_seen captured |
| `link_config_ack_power_17.jsonl` | Fail unknown_target |
| `link_history_lora_real.jsonl` | **Real RSSI/SNR data** |
| `stub_config_rejected.jsonl` | Updated |
| `unsafe_control_rejected.jsonl` | PASS |

---

## Example: links after LoRa up

```
policy=AUTO active=lora_heltec
lora_heltec: avail=True health=100 rssi=-3 snr=13 loss=0%
```

## Example: vehicle_seen (NSU serial)

```json
{"t":"vehicle_seen","src":"tx","dst":"nsu","p":{"vehicle_id":"BOAT-001","rssi":-3,"snr":12.5}}
```

## Example: unsafe reject

```json
{"t":"command_rejected","reason":"control_disabled","ok":false}
```

---

## Blockers for full ACCEPT

1. Fix NSU `p.*` parsing in `LinkManager::handleNsuCommand`
2. Investigate ping→pong mid correlation / CMD ping handler
3. NSU.2: COM reopen without ESP reset

---

## M17.0 read-only client

**Closer but not ready.** Usable samples: `links_snapshot`, `link_history`, `vehicle_seen`, `command_rejected`. Blocked: policy/config writes, explicit ping contract.

---

_Run #2 completed 2026-07-12._
