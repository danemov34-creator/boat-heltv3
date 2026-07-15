# Export for А.Р.Г.О — NSU Gateway USB Contract (M17.0 / M17.1)

**Source repo:** `C:\Users\Home\Desktop\boat-heltec`  
**Export date:** 2026-07-12 (NSU.2.1 + PASSPORT.1 refresh)  
**Commit hash:** _none (working tree, no git commits)_  
**Firmware version:** `0.3.0-heltec`  
**Tasks:** M.HELTec.GATEWAY.EXPORT_FOR_ARGO, M.HELTec.GATEWAY.NSU.2, **M.HELTec.GATEWAY.NSU.2.1**, **M.HELTec.PASSPORT.GPS.1**, **M.PICO2.SENSORS.MLX90393.1**

## Purpose

NSU Gateway USB JSON Lines contract for А.Р.Г.О / UGCS-X V2.0:

- **M17.0** — read-only parser (links, history, vehicle_seen, rejections)
- **M17.1** — control-plane writes (policy, config, hello/heartbeat, ping)

## Architecture

```
НСУ А.Р.Г.О
  → USB Serial JSON Lines @ 115200
  → Heltec TX Gateway (GATEWAY_NSU)
  → GatewayRouter → LinkManager → LinkDriver[]
  → Commander / BOAT-001
```

## Message stability (NSU.2)

| Category | Messages |
|----------|----------|
| **Stable (hardware verified)** | `gateway_hello`, `gateway_status`, `tx_heartbeat`, `links_snapshot`, `link_policy_ack`, `link_config_ack`, `link_history`, `pong`, `vehicle_seen`, `command_rejected`, `error`, `passport_snapshot`, `device_identity_unknown`, `vehicle_identity_ack`, `vehicle_status` |
| **Stable (schema)** | `vehicle_status`, `command_ack`, `raw_test`, `range_test`, `protocol_error` |
| **LoRa-only (not on NSU USB)** | `tx_hb` |

## Safe vs unsafe

### Safe control-plane (M17.1)

`get_links`, `get_link_history`, `set_link_policy`, `set_link_config`, `ping`, `nsu_hello`, `nsu_heartbeat`, `range_test_*`, diagnostics.

### Unsafe / rejected

`manual_control`, `mc`, `throttle`, `steering`, `motor`, `servo`, `direct_drive`, `route_execute`, `mission_start`, `swarm_execute` → `command_rejected` (`reason=control_disabled`, `p.rejected_type`).

## Samples

Directory: `samples/`

| File | Type | Notes |
|------|------|-------|
| `gateway_hello.jsonl` | hardware | Handshake + capabilities |
| `gateway_status.jsonl` | hardware | Boot status |
| `tx_heartbeat.jsonl` | hardware | USB periodic + ack |
| `links_snapshot_auto.jsonl` | hardware | 4 links, capabilities |
| `link_policy_ack_manual_lora.jsonl` | hardware | mode=MANUAL |
| `link_config_ack_power_17.jsonl` | hardware | tx_power_dbm=17 |
| `link_history_lora.jsonl` | hardware | samples array |
| `ping_pong_lora.jsonl` | hardware | pong + RTT/RSSI/SNR |
| `command_rejected_manual_control.jsonl` | hardware | rejected_type=mc |
| `unsupported_capability_stub.jsonl` | hardware | capability_not_supported |
| `reconnect_get_links.jsonl` | hardware | After COM reopen |
| `passport_snapshot_gps_no_fix.hardware.jsonl` | hardware | GPS UART indoor, no fix |
| `vehicle_status_gps_no_fix.hardware.jsonl` | hardware | GPS runtime indoor |
| `passport_snapshot_gps_fix.synthetic.jsonl` | synthetic | GPS fix example |
| `vehicle_status_gps_fix.synthetic.jsonl` | synthetic | GPS fix runtime |
| `pico_sensor_status_mlx90393_detected.synthetic.jsonl` | synthetic | Pico2 → CMD status |
| `pico_sensor_status_mlx90393_not_detected.synthetic.jsonl` | synthetic | MLX not on I2C |
| `passport_snapshot_mlx90393_pico2_detected.synthetic.jsonl` | synthetic | Passport mag block |
| `passport_snapshot_mlx90393_pico2_not_seen.synthetic.jsonl` | synthetic | pico2_not_seen |
| `vehicle_status_mlx90393_pico2_detected.synthetic.jsonl` | synthetic | Runtime mag |
| `vehicle_status_mlx90393_pico2_not_seen.synthetic.jsonl` | synthetic | Runtime pico2_not_seen |
| `control_block_inventory.synthetic.jsonl` | synthetic | CONTROL.INVENTORY.0 |
| `control_block_inventory.hardware.jsonl` | hardware_pending | Live capture stub |
| `control_status_snapshot.hardware.jsonl` | synthetic/partial | Read-only status example |
| `*.hardware.jsonl` | hardware | Raw captures with `_meta` |

## Control inventory (Test Polygon / M19 prep)

- Docs: `control_block_inventory.md`, `control_block_inventory.json`, `control_command_contract_draft.md`, `control_block_inventory_report.md`
- Read-only NSU messages: `request_control_block_inventory`, `request_control_status`
- Tool:
  ```powershell
  python tools/nsu_usb_gateway_test.py --port COMx --request-control-inventory BOAT-001
  python tools/nsu_usb_gateway_test.py --port COMx --request-control-status BOAT-001
  ```
- **No runtime actuator control** in this stage.

## Tools

```powershell
python tools/collect_export_for_argo.py COM6
python tools/validate_export_for_argo.py
python tools/package_export_for_argo.py
python tools/nsu_usb_gateway_test.py --port COM6 --get-links
python tools/nsu_usb_gateway_test.py --port COM6 --gps-status BOAT-002
python tools/nsu_usb_gateway_test.py --port COM6 --mag-status BOAT-002
python tools/nsu_usb_gateway_test.py --port COM6 --sensor-status BOAT-002
python tools/nsu_usb_gateway_test.py --port COM6 --wait-gps-fix BOAT-002 --gps-fix-timeout 300
python tools/pico2_sensor_test.py --port COM34 --mag-status
```

## Hardware

| Device | COM | MAC |
|--------|-----|-----|
| TX Gateway | COM6 | `70:af:09:d6:55:d8` |
| CMD BOAT-002 | COM33 | `70:af:09:d3:8c:34` (`hardware_uid=esp32-348cd309af70`) |

## Recheck

See `recheck_report.md` → **READY_FOR_ARGO_M17_1_CONTROL_PLANE**, **READY_FOR_ARGO_M18_GPS_PASSPORT_IMPORT**, **READY_WITH_FOLLOWUPS (MLX90393)**

## Zip package

`export_for_argo_m17.zip` at repo root (generated by `tools/package_export_for_argo.py`).
