# NSU USB Serial Contract Test Plan — M.HELTec.GATEWAY.NSU.2 / NSU.2.1

**Firmware:** `0.3.0-heltec`  
**Tool:** `tools/nsu_usb_gateway_test.py`

## Preconditions

- Heltec TX flashed (`heltec_tx`) on COM port (e.g. COM6)
- Optional: Heltec CMD (`heltec_cmd`) on second COM for ping/pong
- `pip install pyserial`

## Boot / reconnect notes

- Opening COM may reset ESP32 (RTS). Tool drains boot JSON for 2 s before commands.
- After reset, expect unsolicited `gateway_hello` and `gateway_status`, then periodic `tx_heartbeat`.
- Stream must remain JSON Lines only (`kDebugLogsOnUsbSerial=false`).

## Test matrix

| # | Command | Expected | Exit |
|---|---------|----------|------|
| 1 | `--hello` | `gateway_hello` with `ack=mid` | 0 |
| 2 | `--heartbeat` | `tx_heartbeat` with `ack=mid` or periodic | 0 |
| 3 | `--get-links` | `links_snapshot`, 4 links, capabilities | 0 |
| 4 | `--set-policy AUTO` | `link_policy_ack` ok, mode=AUTO | 0 |
| 5 | `--set-policy MANUAL --link lora_heltec` | mode=MANUAL, active=lora_heltec | 0 |
| 6 | `--set-power lora_heltec 17` | `applied.tx_power_dbm=17` | 0 |
| 7 | `--get-link-history lora_heltec` | `link_history` with samples array | 0 |
| 8 | `--ping BOAT-001 --link lora_heltec --ping-wait-link` | USB `pong` with `ack=mid`, `p.rtt_ms`; or `ping_timeout` if CMD offline | 0 / 3 |
| 9 | `--unsafe-reject-test` | `command_rejected`, reason=control_disabled | 0 |
| 10 | `--reconnect-test` | after reopen: hello/get_links, JSON-only | 0 |

## Safety (must not pass)

- `manual_control`, `mc`, `throttle`, `steering`, `motor`, `servo`, `route_execute`, `mission_start`, `swarm_execute`

## Ping options (NSU.2.1)

| Flag | Default | Purpose |
|------|---------|---------|
| `--ping-timeout-ms` | 10000 | Client wait (firmware timeout 8000 ms + margin) |
| `--ping-wait-link` | off | Wait for `vehicle_seen` before ping |
| `--trace-ping` | off | Show `diagnostic` messages with `p.scope=ping_trace` |
| `--ping-verbose` | off | Show heartbeats during ping wait |
| `--ping-no-reset` | off | Open COM without DTR reset (keep LoRa warm) |

## Validation

```powershell
python -m platformio run -e heltec_tx
python -m platformio run -e heltec_cmd
python tools/validate_export_for_argo.py
```

## Hardware acceptance (2026-07-12)

COM **COM6** (TX), **COM33** (CMD). See `docs/export_for_argo/recheck_report.md`.
