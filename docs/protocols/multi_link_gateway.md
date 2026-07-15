# Multi-link Gateway — LinkManager

**Task:** M.HELTec.GATEWAY.LINKMANAGER.1

## Architecture

```
NSU USB Serial → GatewayRouter → LinkManager → LinkDriver[]
```

| Driver | Status | Transport |
|--------|--------|-----------|
| `lora_heltec` | **real** | `sx1262_lora` |
| `nrf24_stub` | development | `nrf24` |
| `wifi_mesh_stub` | development | `wifi_mesh` |
| `future_radio_stub` | development | `future_radio` |

## Policy modes

| Mode | Status |
|------|--------|
| AUTO | implemented — best health link |
| MANUAL | implemented — primary link |
| DUAL_SAFE | development |
| FAILOVER | development |
| BROADCAST_ALL_SAFE | development |

See `docs/protocols/link_policy.md`.

## REST API

- `GET /api/links`
- `POST /api/links/policy`
- `POST /api/links/config`
- `GET /api/links/history?link=lora_heltec`
- `POST /api/links/reset-stats`

## NSU commands

- `get_links`, `set_link_policy`, `set_link_config`, `get_link_history`

See `docs/protocols/nsu_usb_gateway.md`.
