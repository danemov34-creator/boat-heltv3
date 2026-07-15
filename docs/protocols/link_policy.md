# Link policy

## AUTO

Selects the available link with the highest `health_score` (typically `lora_heltec` when LoRa is up).

If no link is available → route error `no_available_link`.

## MANUAL

Uses `primary` link from policy. If unavailable → `selected_link_unavailable`.

## Development modes

`DUAL_SAFE`, `FAILOVER`, `BROADCAST_ALL_SAFE` — visible in API/UI but return `not_implemented` when applied.

## Health score (0..100)

- Base 100 when available and recent traffic
- `-30` if `last_seen_age_ms > 3000`
- `0` if `last_seen_age_ms > 10000`
- Packet loss / RSSI / SNR / parse errors degrade further

## Per-link config

Applied only when driver capabilities allow (e.g. `tx_power_dbm` on `lora_heltec`). Stubs return `capability_not_supported`.
