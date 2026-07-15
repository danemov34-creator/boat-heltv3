# GatewayLinkStatus — Link Metrics Schema

**Task:** M.HELTec.GATEWAY.EXPORT_FOR_ARGO  
**Used in:** `links_snapshot.p.links[]`, `link_history.p.samples[]` (subset)

## Object: GatewayLinkStatus

| Field | Type | Nullable | Unit | Example | Notes |
|-------|------|----------|------|---------|-------|
| `name` | string | no | — | `lora_heltec` | Driver id |
| `enabled` | bool | no | — | `true` | Driver enabled flag |
| `available` | bool | no | — | `true` | Can send now |
| `selected` | bool | no | — | `true` | Active/selected link |
| `role` | string | no | — | `primary` | `primary` / `development` / `backup` |
| `transport` | string | no | — | `sx1262_lora` | Physical transport id |
| `health_score` | int | no | 0..100 | `100` | See link_policy.md formula |
| `rssi_last` | int | yes | dBm | `-18` | Omit if capability.rssi=false |
| `rssi_min` | int | yes | dBm | `-22` | |
| `rssi_max` | int | yes | dBm | `-16` | |
| `snr_last` | float | yes | dB | `12.0` | Omit if capability.snr=false |
| `snr_min` | float | yes | dB | `11.75` | |
| `snr_max` | float | yes | dB | `13.75` | |
| `packet_loss_percent` | float | no | % | `0` | 0 if no TX yet |
| `rtt_last_ms` | int | no | ms | `120` | Last measured RTT |
| `rtt_avg_ms` | int | no | ms | `135` | Rolling average |
| `last_seen_age_ms` | int | no | ms | `129` | Age since last RX |
| `tx_count` | int | no | count | `328` | Packets sent |
| `rx_count` | int | no | count | `328` | Packets received |
| `tx_bytes` | int | no | bytes | `29526` | |
| `rx_bytes` | int | no | bytes | `47980` | |
| `parse_errors` | int | no | count | `0` | |
| `oversized_drops` | int | no | count | `0` | |
| `retry_count` | int | no | count | `0` | |
| `error_count` | int | no | count | `0` | |
| `tx_power_dbm` | int | no | dBm | `14` | Current TX power |
| `frequency_hz` | int | no | Hz | `868000000` | LoRa center freq |
| `bandwidth_hz` | int | no | Hz | `125000` | |
| `spreading_factor` | int | no | — | `7` | SF7 |
| `coding_rate` | int | no | — | `5` | CR 4/5 |
| `sync_word` | int | no | — | `18` | 0x12 |
| `warning` | string | no | — | `""` | Human warning |
| `status_note` | string | yes | — | `development` | Stub drivers |
| `capabilities` | object | no | — | `{...}` | See link_capabilities_schema.md |

## links_snapshot top-level fields

| Field | Type | Example |
|-------|------|---------|
| `policy_mode` | string | `AUTO` |
| `active_link` | string | `lora_heltec` |
| `primary_link` | string | `lora_heltec` |
| `backup_link` | string | `nrf24_stub` |
| `policy_modes` | string[] | all enum values |
| `implemented_policy_modes` | string[] | `AUTO`, `MANUAL` |
| `links` | GatewayLinkStatus[] | 4 drivers |

## link_history sample (subset)

| Field | Type | Notes |
|-------|------|-------|
| `timestamp_ms` | int | Sample time |
| `health_score` | int | 0..100 |
| `rssi` | int | dBm |
| `snr` | float | dB |
| `packet_loss_percent` | float | % |
| `rtt_ms` | int | ms |
| `tx_count` | int | |
| `rx_count` | int | |
| `last_seen_age_ms` | int | |

## Rules

1. **Do not fake RSSI/SNR** — if `capabilities.rssi=false`, omit `rssi_last` or leave unset; stubs have no fake values.
2. **health_score** range 0..100; unavailable link → 0.
3. **Stub links** — `available=false`, `health_score=0`, `warning=development`.
4. **Real link** — `lora_heltec` with LoRa peer shows health up to 100.

## Hardware example (2026-07-12)

From `samples/links_snapshot_auto.jsonl`:

- `lora_heltec`: health=100, rssi=-18, snr=12, rx_count=328
- `nrf24_stub`: available=false, no rssi_last/snr_last fields
