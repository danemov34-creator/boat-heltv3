# Acceptance Report — Export for А.Р.Г.О (NSU.2 / NSU.2.1)

**Tasks:** M.HELTec.GATEWAY.EXPORT_FOR_ARGO, M.HELTec.GATEWAY.NSU.2, **M.HELTec.GATEWAY.NSU.2.1**, **M.HELTec.PASSPORT.GPS.1**  
**Date:** 2026-07-12

## Summary

| Field | Value |
|-------|-------|
| hardware_acceptance_performed | **yes** |
| TX COM | COM6 |
| CMD COM | COM33 |
| firmware | 0.3.0-heltec |

## Test results (COM6 + COM33)

| Check | Result |
|-------|--------|
| gateway_hello / nsu_hello | **PASS** |
| tx_heartbeat (USB) | **PASS** |
| gateway_status (boot) | **PASS** |
| get_links | **PASS** |
| set_policy AUTO / MANUAL | **PASS** |
| set_power lora 17 dBm | **PASS** |
| get_link_history | **PASS** |
| ping → pong (USB) | **PASS** (RTT ~274–2462 ms, hardware sample in `ping_pong_lora.hardware.jsonl`) |
| stub config reject | **PASS** (capability_not_supported) |
| unsafe mc | **PASS** (rejected_type=mc) |
| reconnect get_links | **PASS** |
| Serial JSON-only | **PASS** |

## M.HELTec.PASSPORT.GPS.1 (indoor)

| Check | Result |
|-------|--------|
| GPS UART bytes on CMD | **PASS** (rx_bytes ~13k+, sentences ~467) |
| gps_ok / age_ms fresh | **PASS** |
| checksum_fail | **PASS** (0) |
| has_fix indoors | **PASS** (false allowed) |
| lat/lon null without fix | **PASS** |
| passport_snapshot GPS block | **PASS** (hardware sample) |
| vehicle_status GPS block | **PASS** (hardware sample) |
| Outdoor GPS fix | **PENDING** |

## M.PICO2.SENSORS.MLX90393.1 (software only)

| Check | Result |
|-------|--------|
| Pico2 firmware build | **PASS** |
| CMD + TX builds | **PASS** |
| Synthetic passport/vehicle_status samples | **PASS** |
| Upload / flashing | **SKIPPED** (intentional) |
| Hardware MLX90393 on Pico 2 | **PENDING** |

## Blockers closed (NSU.2 / NSU.2.1)

1. ~~p.* parsing~~ — fixed
2. ~~tx_heartbeat on USB~~ — implemented
3. ~~gateway_hello~~ — implemented
4. ~~set_link_policy/config~~ — hardware verified
5. ~~USB ping → pong correlation~~ — fixed (pending table + LoRa retry with fresh `radio_mid`; register pending before enqueue)

## Remaining notes

- COM reopen may RTS-reset ESP32 (documented; boot hello + drain in tools)
- M17.0 read-only clients must not send write commands until M17.1 phase

## Recommendation

**ACCEPT** — export ready for А.Р.Г.О M17.1 control-plane integration.

**M.PICO2.SENSORS.MLX90393.1:** **ACCEPT_WITH_FOLLOWUPS** — software/build/docs complete; hardware E2E pending combined flashing.

Collect:

```powershell
python tools/collect_export_for_argo.py COM6
python tools/package_export_for_argo.py
```
