# NSU Gateway USB Serial — JSON Lines Contract

**Version:** v1 (protocol field `"v":1`)  
**Task:** M.HELTec.GATEWAY.EXPORT_FOR_ARGO

## Transport

| Parameter | Value |
|-----------|-------|
| Interface | USB Type-C CDC (`Serial`) |
| Baud | **115200** (8N1) |
| Encoding | UTF-8 |
| Framing | **One JSON object per line**, newline-terminated (`\n`) |
| Max line | 512 bytes (`kNsuMaxLineBytes`) |
| Debug logs on Serial | **No** (`kDebugLogsOnUsbSerial=false`) |

## Envelope

### Required fields (all messages)

| Field | Type | Description |
|-------|------|-------------|
| `v` | int | Protocol version. Must be `1`. |
| `src` | string | Source id: `nsu`, `tx`, `BOAT-001`, etc. |
| `dst` | string | Destination: `nsu`, `tx`, vehicle id, `fleet` |
| `t` | string | Message type |

### Optional fields

| Field | Type | Description |
|-------|------|-------------|
| `mid` | string | Message id. Required for requests; present on unsolicited TX messages. |
| `ack` | string | Reply correlation: **must equal request `mid`** for responses. |
| `ts` | number | Timestamp (ms, device uptime or epoch fragment) |
| `ok` | bool | Success flag on ack/reject messages |
| `reason` | string | Error/reject reason code |
| `p` | object | Payload |

### Aliases (NSU → TX input only)

Accepted on ingest, normalized internally:

- `source` → `src`
- `target` → `dst`
- `type` → `t`
- `payload` → `p`

## Rules

1. **One JSON object per line** — no multi-line JSON.
2. **UTF-8** text; invalid UTF-8 should be treated as parse error.
3. **Unknown fields** — receivers MUST ignore unknown top-level and `p` fields.
4. **Unsupported version** — reject with `protocol_error` / `reason=unsupported_version`.
5. **Malformed JSON** — emit `protocol_error` with `reason=invalid_json`; line discarded.
6. **Oversized line** (>512 B) — emit `error` with `reason=oversized_line`.
7. **Responses to requests** — include `ack=<request.mid>`.
8. **Unsafe control** — reject with `t=command_rejected`, `ok=false`, `reason=control_disabled`, `p.rejected_type`.
9. **No debug text** on protocol stream when `kDebugLogsOnUsbSerial=false` (current default).

## Serial reconnect behavior

| Behavior | Status |
|----------|--------|
| Re-open COM port | Works; `get_links` responds |
| ESP32 reset on open | **Yes** — RTS auto-reset on CP210x |
| Boot after reconnect | Unsolicited `gateway_hello` + `gateway_status` |
| Handshake | `nsu_hello` → `gateway_hello` (NSU.2) |

## Boot messages (NSU.2)

- Unsolicited `gateway_hello` + `gateway_status` after boot
- Periodic `tx_heartbeat` (~1.5 s) on USB Serial
- Unsolicited `vehicle_seen` when LoRa peer active

## Debug logs blocker

**Current firmware:** debug logs are **NOT** shared with NSU Serial (`kDebugLogsOnUsbSerial=false`).  
**Status:** OK for M17.0 read-only. If enabled in future builds → **BLOCKER** for NSU.2.

## Request example (NSU → TX)

```json
{"v":1,"src":"nsu","dst":"tx","t":"get_links","mid":"nsu-links-001","p":{}}
```

## Response example (TX → NSU)

```json
{"v":1,"src":"tx","dst":"nsu","t":"links_snapshot","ack":"nsu-links-001","ts":2360,"p":{"policy_mode":"AUTO","active_link":"lora_heltec","links":[]}}
```

## Reject example

```json
{"v":1,"src":"tx","dst":"nsu","t":"command_rejected","ack":"unsafe-001","ok":false,"reason":"control_disabled","ts":27351,"p":{}}
```

See `message_types.md`, `safety_boundaries.md`, `samples/`.
