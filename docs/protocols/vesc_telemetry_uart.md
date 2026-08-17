# VESC telemetry UART protocol (`vesc_telemetry_json_lines_v0`)

UART JSON Lines @ **115200**, newline-terminated, max line **512** bytes.

**SAFETY:** Commander ↔ VESC Gateway is a **telemetry / config-session bridge only**.
Commander must **never** send motor commands, `COMM_SET_DUTY` / `COMM_SET_CURRENT` /
`COMM_SET_RPM`, throttle, or raw VESC binary passthrough on this UART.

Envelope (full form):

```json
{"v":1,"src":"vesc_gw","dst":"cmd","t":"<type>","mid":"vg-001","ts":123456,"p":{}}
```

Compact aliases may omit `p` and place fields on the root.

## Messages (Gateway → Commander)

### `vesc_gateway_hello` (alias `vg_hello`)

```json
{"v":1,"t":"vesc_gateway_hello","p":{"gateway_id":"VG-001","vehicle_id":"BOAT-001","fw":"1.0.0","ble_connected":false}}
```

### `vesc_telemetry` (alias `vt`)

```json
{"v":1,"t":"vesc_telemetry","p":{"vin":48.2,"ib":12.5,"im":40.0,"p":600.0,"duty":0.35,"erpm":12000,"temp_mos":42.0,"temp_motor":38.0,"fault_code":0,"seq":10,"source":"gateway_poll"}}
```

Compact keys accepted: `ib`/`iin`, `im`/`imotor`, `p`/`pin`, `du` (duty×1000 int), `tf`/`tm`, `f`, `ble`, `cfg`.

### `vesc_status` (alias `vs`)

Gateway health: polling, BLE, CRC/frame counters, ids.

### `vesc_config_session` (alias `vcs`)

```json
{"v":1,"t":"vesc_config_session","p":{"config_session":true,"ble_connected":true,"polling_paused":true}}
```

## Compact LoRa (`vt`) CMD → TX

Keep serialized size under **~180–220** bytes:

```json
{"v":1,"t":"vt","id":"VG-001","vid":"BOAT-001","seq":10,"vin":48.2,"ib":12.5,"im":40.0,"p":600.0,"du":350,"erpm":12000,"tf":42.0,"tm":38.0,"f":0}
```

TX expands `vt` → USB `vesc_telemetry` for ARGO (`iin`/`battery_current`, `imotor`, `pin`, `duty=du/1000`, temps, fault, optional `ble`/`cfg`).

## Rejected inbound types

Any of `COMM_SET_*`, `vesc_set_*`, `throttle`, `motor_cmd`, etc. increments `rejected_motor_cmds` and is ignored.
