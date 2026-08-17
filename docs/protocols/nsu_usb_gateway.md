# NSU USB Serial Gateway — Heltec TX

**Tasks:** M.HELTec.GATEWAY.NSU.1, **M.HELTec.GATEWAY.NSU.2**

## Architecture

```
Ноутбук / НСУ А.Р.Г.О.
    ↕ USB Type-C (CDC COM port, JSON Lines)
Heltec TX (GATEWAY_NSU)
    ↕ LoRa JSON Lines
Commander / BOAT-001 / fleet / swarm (mock)
```

TX default mode: **GATEWAY_NSU**. Web UI / AP is service-only; `operation_mode` is read-only.

## USB Serial channel

- **Transport:** onboard Type-C USB CDC (`Serial` @ 115200)
- **Framing:** newline-terminated JSON Lines (UTF-8)
- **Max line:** 512 bytes
- **Protocol mode:** debug logs are **not** printed to Serial (`kDebugLogsOnUsbSerial=false`)
- **Diagnostics:** only as JSON `t:diagnostic` if needed

## Envelope (v1)

```json
{"v":1,"src":"nsu|tx","dst":"nsu|tx|BOAT-001","t":"message_type","mid":"...","ack":"...","ts":123456,"p":{}}
```

- Requests with `mid` → response with `ack=mid`
- Malformed JSON → `protocol_error`
- Unsafe control → `command_rejected` (`reason: control_disabled`, `p.rejected_type`)

## Handshake (NSU.2)

| NSU → TX | TX → NSU |
|----------|----------|
| `nsu_hello` | `gateway_hello` (ack or boot unsolicited) |
| `nsu_heartbeat` | `tx_heartbeat` (ack) |

Boot: TX emits unsolicited `gateway_hello` + `gateway_status`, then periodic `tx_heartbeat` (~1.5 s).

## NSU commands (link manager)

| Command | Response |
|---------|----------|
| `get_links` | `links_snapshot` |
| `set_link_policy` | `link_policy_ack` (`p.mode`, `p.active_link`) |
| `set_link_config` | `link_config_ack` (`p.link`, `p.applied`) |
| `get_link_history` | `link_history` |
| `ping` (dst=vehicle) | `pong` (`ack`=original NSU `mid`, `p.rtt_ms`, `p.rssi`, `p.snr`) or `error` (`ping_timeout`) |

### Ping correlation (NSU.2.1)

- NSU sends `t=ping` with unique `mid` (nsu_mid).
- TX maps internal LoRa `radio_mid` → `nsu_mid` in bounded pending table (max 4).
- LoRa ping includes `nsu_mid` echo; CMD responds with `pong.reply_to=radio_mid` and optional `nsu_mid`.
- USB response: `t=pong`, `ack=<original nsu_mid>`, `ok=true`, `p.{vehicle_id,link,rtt_ms,rssi,snr}`.
- Retries use fresh `radio_mid` to avoid CMD dedupe suppressing retransmits.
- Optional compile-time JSON diagnostics: `t=diagnostic`, `p.scope=ping_trace`, stages `usb_ping_received` … `usb_pong_sent`.

Payload fields live in **`p.*`** (also accepts legacy top-level aliases after normalize).

## Rejected (control disabled)

`manual_control`, `mc`, `throttle`, `steering`, `arm`, `motor`, `servo`, `direct_drive`, `route_execute`, `mission_start`, `swarm_execute`, …

**M19.0 exception (compile-time):** when `-DM19_LOOPBACK_ENABLED=true`, NSU may send `control_loopback_ping`, `control_loopback_intent_echo`, `control_neutral_echo` for echo-only diagnostics. See `docs/protocols/m19_loopback.md`. Physical actuators stay off.

## Reconnect / COM reopen

ESP32 may reset when COM is opened (RTS). After reset:

1. Unsolicited `gateway_hello` + `gateway_status`
2. Parser resyncs on newline boundaries
3. `get_links` works without manual reset
4. No auto command execution

Test tool drains boot traffic before sending commands.

## Tooling

```powershell
python tools/nsu_usb_gateway_test.py --port COM6 --hello
python tools/nsu_usb_gateway_test.py --port COM6 --get-links
python tools/nsu_usb_gateway_test.py --port COM6 --set-policy MANUAL --link lora_heltec
python tools/nsu_usb_gateway_test.py --port COM6 --ping BOAT-001 --link lora_heltec --ping-wait-link --ping-timeout-ms 10000
python tools/nsu_usb_gateway_test.py --port COM6 --ping BOAT-001 --link lora_heltec --trace-ping
python tools/nsu_usb_gateway_test.py --port COM6 --reconnect-test
```

See `docs/testing/nsu_usb_contract_test_plan.md`.
- `POST /api/nsu-uplink/send-test-to-nsu`

## PC test tool

```powershell
pip install pyserial
python tools/nsu_usb_gateway_test.py --port COM7 --ping BOAT-001
python tools/nsu_usb_gateway_test.py --port COM7 --raw-test
python tools/nsu_usb_gateway_test.py --port COM7 --listen
```

## Notes

- Pult / TX12 USB HID remains **frozen** (`pult_status=development`).
- No USB Host, no manual_control, no LoRa `mc` from NSU path.
