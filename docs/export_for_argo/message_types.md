# Message Types Inventory — NSU Gateway

**Task:** M.HELTec.GATEWAY.EXPORT_FOR_ARGO / **NSU.2**

Legend:

- **Status:** `stable` | `experimental` | `planned` | `rejected`
- **M17.0 send:** Should А.Р.Г.О M17.0 read-only client send this? **Default: NO**

## TX → NSU (incoming to А.Р.Г.О)

| Type | Direction | Status | Purpose | Sample file | Notes |
|------|-----------|--------|---------|-------------|-------|
| `links_snapshot` | TX→NSU | stable | LinkManager snapshot | `links_snapshot_auto.jsonl` | Response to `get_links` |
| `link_history` | TX→NSU | stable | Per-link history ring | `link_history_lora.jsonl` | Response to `get_link_history` |
| `link_policy_ack` | TX→NSU | stable | Policy change result | `link_policy_ack_manual_lora.jsonl` | HW: MANUAL verified |
| `link_config_ack` | TX→NSU | stable | Config apply result | `link_config_ack_power_17.jsonl` | HW: tx_power_dbm=17 |
| `vehicle_seen` | TX→NSU | stable | LoRa heartbeat from vehicle | `vehicle_heartbeat.jsonl` | Mapped from LoRa `veh_hb` |
| `passport_snapshot` | TX→NSU | stable | Digital passport | `passport_snapshot_assigned.synthetic.jsonl` | PASSPORT.1; GPS: `passport_snapshot_gps_*.jsonl`; Mag: `passport_snapshot_mlx90393_pico2_*.synthetic.jsonl` |
| `device_identity_unknown` | TX→NSU | stable | Unassigned first contact | `device_identity_unknown.synthetic.jsonl` | PASSPORT.1 |
| `vehicle_identity_ack` | TX→NSU | stable | Provisioning result | `vehicle_identity_ack.synthetic.jsonl` | PASSPORT.1 |
| `vehicle_status` | TX→NSU | stable | Status forward | `vehicle_status_assigned.synthetic.jsonl` | GPS: `vehicle_status_gps_*.jsonl`; Mag: `vehicle_status_mlx90393_pico2_*.synthetic.jsonl` |
| `control_block_inventory` | TX→NSU | stable | Control topology inventory | `control_block_inventory.synthetic.jsonl` | CONTROL.INVENTORY.0; full schema in `control_block_inventory.json` |
| `control_status_snapshot` | TX→NSU | stable | Control safety/status readback | `control_status_snapshot.hardware.jsonl` | Read-only; no actuators |
| `pong` | TX→NSU | stable | Ping reply | `ping_pong_lora.jsonl` | HW: RTT/RSSI/SNR |
| `command_ack` | TX→NSU | stable | LoRa ack forward | — | From LoRa `ack` |
| `command_rejected` | TX→NSU | stable | Unsafe command blocked | `command_rejected_manual_control.jsonl` | `p.rejected_type` |
| `error` | TX→NSU | stable | Route/timeout error | — | e.g. `ping_timeout` |
| `protocol_error` | TX→NSU | stable | Parse/version error | `parse_error_example.jsonl` | synthetic |
| `raw_test` | TX→NSU | stable | Raw LoRa echo | — | |
| `range_test` | TX→NSU | stable | Range test LoRa ack | — | |
| `swarm_route_mock` | TX→NSU | experimental | Mock swarm route | — | mock_only |
| `tx_test` | TX→NSU | experimental | Manual test line | — | Web UI trigger |
| `tx_heartbeat` | TX→NSU | stable | Gateway liveness | `tx_heartbeat.jsonl` | USB + periodic |
| `gateway_hello` | TX→NSU | stable | Boot/handshake | `gateway_hello.jsonl` | NSU.2 |
| `gateway_status` | TX→NSU | stable | Gateway snapshot | `gateway_status.jsonl` | NSU.2 boot |
| `fleet_snapshot` | TX→NSU | planned | Fleet table | — | NSU.2 |

## NSU → TX (outgoing from А.Р.Г.О)

| Type | Implemented | Safe | M17.0 send? | Response | Notes |
|------|-------------|------|-------------|----------|-------|
| `get_links` | yes | yes | **no** | `links_snapshot` | Read-only phase: parse responses only |
| `get_link_history` | yes | yes | **no** | `link_history` | |
| `set_link_policy` | yes | yes | M17.1 | `link_policy_ack` | |
| `set_link_config` | yes | yes | M17.1 | `link_config_ack` | |
| `ping` | yes | yes | M17.1 | `pong` or `error` | |
| `nsu_hello` | yes | yes | M17.1 | `gateway_hello` | |
| `nsu_heartbeat` | yes | yes | M17.1 | `tx_heartbeat` | |
| `request_status` | yes | yes | **no** | LoRa forward | |
| `request_passport` | yes | yes | **no** | LoRa forward | |
| `request_control_block_inventory` | yes | yes | **no** | `control_block_inventory` | CONTROL.INVENTORY.0 read-only |
| `request_control_status` | yes | yes | **no** | `control_status_snapshot` | CONTROL.INVENTORY.0 read-only |
| `provision_vehicle_identity` | yes | yes (identity only) | **no** | `vehicle_identity_ack` | PASSPORT.1 |
| `raw_test` | yes | yes | **no** | `raw_test` | |
| `range_test_start` | yes | yes | **no** | `command_ack` | |
| `range_test_stop` | yes | yes | **no** | `command_ack` | |
| `range_test_reset` | yes | yes | **no** | `command_ack` | |
| `command_mock` | yes | yes | **no** | LoRa forward | |
| `swarm_task_mock` | yes | yes | **no** | `swarm_route_mock` | mock only |
| `manual_control` | rejected | **no** | **no** | `command_rejected` | |
| `mc` | rejected | **no** | **no** | `command_rejected` | |
| `throttle` | rejected | **no** | **no** | `command_rejected` | |
| `steering` | rejected | **no** | **no** | `command_rejected` | |
| `motor` | rejected | **no** | **no** | `command_rejected` | |
| `servo` | rejected | **no** | **no** | `command_rejected` | |
| `direct_drive` | rejected | **no** | **no** | `command_rejected` | |
| `bind_req` | not via NSU | — | **no** | — | use bind UI / LoRa |

## Link routing fields (NSU → TX routed messages)

Optional on ping and other routed messages:

- `link` — force link name, e.g. `lora_heltec`
- `link_policy` — `auto` | `manual`
- `p.link` — same as `link`

## Type mapping LoRa ↔ NSU

| LoRa RX | NSU USB TX |
|---------|------------|
| `veh_hb` | `vehicle_seen` |
| `passport` / `passport_snapshot` | `passport_snapshot` |
| `cbi` / `control_block_inventory` | `control_block_inventory` |
| `cst` / `control_status_snapshot` | `control_status_snapshot` |
| `device_identity_unknown` | `device_identity_unknown` |
| `vehicle_identity_ack` | `vehicle_identity_ack` |
| `pong` | `pong` |
| `ack` | `command_ack` |
| `raw` | `raw_test` |
| `rng_ack` | `range_test` |
| `status` | `vehicle_status` |
