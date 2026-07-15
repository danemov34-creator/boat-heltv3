# Recheck Report — NSU.2.1 / А.Р.Г.О M17.1 Control Plane

**Task:** M.HELTec.GATEWAY.NSU.2.1 — Stable USB Ping/Pong Correlation  
**Date:** 2026-07-12  
**Firmware:** `0.3.0-heltec`

## M.HELTec.PASSPORT.1 (2026-07-12)

| Area | Status |
|------|--------|
| Identity NVS on CMD | **IMPLEMENTED** |
| passport_snapshot | **IMPLEMENTED** (synthetic samples) |
| device_identity_unknown | **IMPLEMENTED** |
| provision_vehicle_identity | **IMPLEMENTED** |
| vehicle_identity_ack | **IMPLEMENTED** |
| TX Gateway routing | **IMPLEMENTED** |
| Hardware E2E capture | **PASS** (2026-07-12, COM6 TX + COM33 CMD, BOAT-002) |

**Recheck:** `READY_FOR_ARGO_M18_PASSPORT` — compact LoRa identity verified on hardware.

## M.HELTec.PASSPORT.GPS.1 (2026-07-12)

| Area | Status |
|------|--------|
| GPS UART on CMD (NEO-M8N) | **IMPLEMENTED** |
| `sensor_status.gps` in passport_snapshot | **IMPLEMENTED** |
| `p.gps` in vehicle_status | **IMPLEMENTED** |
| TX Gateway LoRa `gu` → NSU expansion | **IMPLEMENTED** |
| Indoor hardware (no fix) | **PASS** — gps_ok=true, rx_bytes growing, checksum_fail=0, lat/lon=null |
| Outdoor fix capture | **PENDING** — synthetic samples only |
| Raw NMEA to NSU | **NOT enabled** (raw_nmea_available=true only) |

**Recheck:** `READY_FOR_ARGO_M18_GPS_PASSPORT_IMPORT` — indoor GPS passport samples valid.

## M.PICO2.SENSORS.MLX90393.1 (2026-07-12)

| Area | Status |
|------|--------|
| Pico 2 sensor node firmware | **IMPLEMENTED** (`navigation/pico2_sensor_node/`) |
| MLX90393 driver on Pico 2 I2C | **IMPLEMENTED** |
| `pico_sensor_status` JSON Lines → CMD UART | **IMPLEMENTED** |
| CMD parser + passport/vehicle_status export | **IMPLEMENTED** |
| TX Gateway LoRa `mg` → NSU expansion | **IMPLEMENTED** |
| Monitor: Pico `mag_status`, CMD `pico_status` / `sensor_status` | **IMPLEMENTED** |
| Build (no upload) | **PASS** — pico2_sensor_node, heltec_cmd, heltec_tx |
| Hardware E2E (MLX + Pico + CMD) | **PENDING** — combined flashing deferred |
| Samples | **SYNTHETIC** — 6 jsonl files |

**Recheck:** `READY_WITH_FOLLOWUPS` — schema and builds ready; hardware acceptance after combined flash.

**Safety:** telemetry/passport only; `used_for_heading=false`; no FC compass params; no manual_control/motor/route.

---

## Summary

| Area | Status |
|------|--------|
| gateway_hello / nsu_hello | **PASS** |
| tx_heartbeat | **PASS** |
| gateway_status | **PASS** |
| get_links | **PASS** |
| set_link_policy | **PASS** |
| set_link_config | **PASS** |
| get_link_history | **PASS** |
| ping → pong (USB, ack=nsu_mid) | **PASS** |
| unsafe rejection | **PASS** |
| reconnect | **PASS** |
| Serial JSON-only | **PASS** |

## Ping/pong root cause (NSU.2.1)

| Stage | Finding |
|-------|---------|
| USB RX / route | OK (`usb_ping_received`, `ping_routed_to_linkmanager`) |
| LoRa TX | OK after fix (`lora_ping_tx`) |
| CMD RX / pong | Intermittent on first attempt; retries required |
| LoRa pong RX | **Was failing** when retry reused same `radio_mid` → CMD dedupe dropped retries |
| USB pong | **Fixed** — correlator maps `radio_mid`/`nsu_mid` → USB `pong` with `ack=nsu_mid` |

**Fix:** register pending **before** LoRa enqueue; start RTT timeout on first air TX; retry with **fresh `radio_mid`**; CMD skips dedupe for `t=ping`.

## Validation

```
python -m platformio run -e heltec_tx   → SUCCESS
python -m platformio run -e heltec_cmd  → SUCCESS
python tools/nsu_usb_gateway_test.py --port COM6 --ping BOAT-001 --link lora_heltec --ping-wait-link → PASS
python tools/collect_export_for_argo.py COM6 → ping_pong_lora.hardware.jsonl (real USB pong)
python tools/validate_export_for_argo.py → 32/32 PASS
```

## Final recheck result

# **READY_FOR_ARGO_M17_1_CONTROL_PLANE**

**Recommendation:** **ACCEPT**

Hardware sample `samples/ping_pong_lora.hardware.jsonl` contains real USB `pong` with `ack=exp-ping-1`, `rtt_ms`, `rssi`, `snr`.
