# GatewayLinkCapabilities Schema

**Task:** M.HELTec.GATEWAY.EXPORT_FOR_ARGO

Object: `capabilities` inside each link in `links_snapshot`.

| Field | Type | Meaning |
|-------|------|---------|
| `rssi` | bool | Last/min/max RSSI metrics available |
| `snr` | bool | Last/min/max SNR metrics available |
| `packet_loss` | bool | Packet loss % tracked |
| `rtt` | bool | RTT metrics tracked |
| `tx_power_control` | bool | `set_link_config.tx_power_dbm` supported |
| `frequency_control` | bool | Frequency change supported |
| `channel_control` | bool | Logical channel index supported |
| `air_rate_control` | bool | Air data rate / SF-BW control |
| `broadcast` | bool | Broadcast send supported |
| `unicast` | bool | Unicast send supported |
| `ack` | bool | Link-level ACK supported |
| `range_test` | bool | Range test on this link |

## Expected values by driver

| Capability | lora_heltec | nrf24_stub | wifi_mesh_stub | future_radio_stub |
|------------|-------------|------------|----------------|-------------------|
| rssi | **true** | false | false | false |
| snr | **true** | false | false | false |
| packet_loss | **true** | true | false | false |
| rtt | **true** | true | false | false |
| tx_power_control | **true** | true | false | false |
| frequency_control | **true** | false | false | false |
| channel_control | false | **true** | false | false |
| air_rate_control | false | **true** | false | false |
| broadcast | **true** | true | true | true |
| unicast | **true** | true | true | true |
| ack | false | false | false | false |
| range_test | **true** | false | false | false |

## UI rules for А.Р.Г.О M17.0

- Show capability badges from this object.
- If `tx_power_control=false` — disable power slider.
- If `rssi=false` — do not display RSSI column; do not substitute zeros.
- If `range_test=false` — hide range test button for that link.

## Reject behavior

Config on unsupported capability → `link_config_ack` with `ok=false`, `reason=capability_not_supported` or `unknown_target` (current firmware bug on empty link name).

Send on unavailable stub → `selected_link_unavailable`.
