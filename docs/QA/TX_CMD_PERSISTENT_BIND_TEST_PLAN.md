# TX.CMD.BIND.2 — Persistent Bind Test Plan

## Automated tests

No embedded unit test framework. Manual/API verification below.

## Expected behavior matrix

| Case | Expected |
|------|----------|
| TX boot, no NVS | UNBOUND |
| TX boot, valid NVS | STALE → RESTORED_BOUND on hb |
| TX reboot | No bind_req spam |
| CMD boot, valid NVS | BOUND/FREE in API |
| CMD offline | TX LOST, persisted=true |
| CMD back online | RESTORED_BOUND without bind |
| Same TX bind again | ok, already_bound_same_tx, token unchanged |
| Other TX bind | already_bound |
| Unbind | Both NVS cleared |
| TX clear-local | TX UNBOUND, warning local_only |
| Corrupt NVS | bind_record_invalid, no crash |
| Full token | Not in API/logs/OLED |
| pult_not_connected | Still blocks control |
| detection_phase_only | control_allowed=false |

## Manual bench checklist

### A. First bind
1. TX + CMD powered, fleet hb visible
2. Bind selected boat
3. State BOUND, API `persisted=true`

### B. Reboot TX
1. Power cycle TX
2. State STALE → RESTORED_BOUND when CMD hb appears
3. No bind_req spam in logs

### C. Reboot CMD
1. CMD loads BOUND
2. TX restores from hb

### D. Both reboot
1. Both boot → bind restores automatically

### E. Loss
1. CMD off → TX LOST (persisted remains)
2. CMD on → RESTORED_BOUND without operator bind

### F. Unbind
1. Unbind on TX
2. Both records cleared
3. Reboot → UNBOUND/FREE

### G. Different TX
1. CMD bound to TX-001
2. TX-002 bind → `already_bound`

## Build

```bash
cd transmitter && python -m platformio run -e heltec_tx && python -m platformio run -e heltec_tx -t buildfs
cd ../commander && python -m platformio run -e heltec_cmd && python -m platformio run -e heltec_cmd -t buildfs
```
