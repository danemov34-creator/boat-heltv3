# LoRa JSON Lines v0.3

Compact one-line JSON per LoRa packet. Max payload: **220 bytes** (warn at **180**).

## Message types

| Compact | Legacy | Direction | Priority |
|---------|--------|-----------|----------|
| `tx_hb` | `tx_heartbeat` | TX → CMD | NORMAL |
| `veh_hb` | `vehicle_heartbeat` | CMD → TX | NORMAL |
| `ping` | — | TX → CMD | HIGH |
| `pong` | — | CMD → TX | HIGH |
| `mc` | `manual_control` | TX → CMD | HIGH |
| `stop` | `stop_control` | TX → CMD | CRITICAL + ACK |
| `raw` | `raw_test` | both | LOW |
| `ack` | — | both | HIGH |
| `rng` | — | TX → CMD | LOW |
| `rng_ack` | — | CMD → TX | LOW |

## Examples

### Heartbeats
```json
{"v":1,"t":"tx_hb","seq":123,"mid":"tx-123","ts":123456,"tx":"TX-001"}
{"v":1,"t":"veh_hb","seq":456,"mid":"boat-123","ts":123456,"vid":"BOAT-001","nid":"boat-001"}
```

### ACK
```json
{"v":1,"t":"ack","mid":"boat-ack-1","ack":"tx-stop-99","ok":true,"from":"BOAT-001"}
```

### Range test
```json
{"v":1,"t":"rng","mid":"tx-rng-12","seq":12,"ts":123456}
{"v":1,"t":"rng_ack","mid":"boat-rng-12","ack":"tx-rng-12","seq":12,"ts":123500,"rssi":-88,"snr":7.5}
```

## Timing (v0.3)

| Parameter | Value |
|-----------|-------|
| Heartbeat interval | 1000 ms |
| Status interval | 3000 ms |
| Manual control rate | 5 Hz max |
| Min LoRa TX interval | 120 ms |
| TX lost timeout | 3000 ms |
| Control timeout | 1500 ms |

## Sequence numbers

Heartbeats include `seq`. Gaps increment `packets_lost_estimate`. Lower seq = reboot (ignored).

## Link health

Score 0–100 from last_seen age, packet loss, RSSI/SNR, parse errors. History in `GET /api/link-history`.

See also: [reliable_ack_layer.md](reliable_ack_layer.md), [manual_control_lora.md](manual_control_lora.md)
