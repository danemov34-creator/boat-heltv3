# Reliable ACK Layer (LoRa v0.3)

Lightweight ACK/retry for critical LoRa messages without full LoRaWAN ADR.

## ACK message

```json
{"v":1,"t":"ack","mid":"boat-ack-123","ack":"tx-456","ok":true,"from":"BOAT-001"}
```

| Field | Description |
|-------|-------------|
| `ack` | `mid` of the message being acknowledged |
| `ok` | `true` if action succeeded |
| `from` | Responder ID (vehicle or TX) |

## Messages requiring ACK

| Message | Priority | Retry |
|---------|----------|-------|
| `stop` | CRITICAL | yes (3×) |
| `mc` | HIGH | no (rate-limited) |
| enable/disable manual | HIGH | planned |

## Retry parameters

- `ack_timeout_ms` = **800**
- `max_retries` = **3**
- On timeout: retransmit same line, increment `retry_count`
- After max retries: `failed_after_retries++`, `stop_ack_status=failed`

## Counters (`/api/protocol`, `/api/diag`)

- `ack_required_sent`
- `ack_received`
- `ack_timeout`
- `retry_count`
- `failed_after_retries`
- `duplicate_ack_count`

## Dedupe

Last **16** `mid` values cached per device.

- Duplicate received → `duplicate_count++`, action **not** repeated
- For `stop`: ACK re-sent anyway (idempotent)
- Prevents double-execution on retry storms

## Priority queue interaction

CRITICAL messages never dropped from queue. LOW priority dropped first on overflow (capacity 24).
