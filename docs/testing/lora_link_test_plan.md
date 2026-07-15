# LoRa link test plan — v0.3

## Prerequisites

- Flash TX + CMD with v0.3.0-heltec (firmware + LittleFS)
- Both boards powered, antennas attached
- Same RF settings (EU868, SF7)

## 1. Heartbeat

- [ ] TX OLED: Link OK, Fleet ≥ 1
- [ ] CMD OLED: TX OK
- [ ] TX Web → Флот: BOAT-001 online
- [ ] `GET /api/protocol`: `last_rx_type` = `veh_hb`

## 2. Gateway mode (TX fix verification)

- [ ] Enable AP on TX (GPIO0 3 s)
- [ ] Web → **Режимы** → «Шлюз НСУ»
- [ ] `GET /api/mode`: `operation_mode=GATEWAY_NSU`, `service_ap_active=true`, `block_reason=none`
- [ ] OLED: `MODE: GATEWAY`, `AP: ON` (AP shown separately, not as mode)

## 3. Ping/pong

- [ ] Select + Bind BOAT-001 on TX
- [ ] TX → Связь → Ping
- [ ] Verify `last_rtt_ms` > 0 in protocol state

## 4. ACK/retry

- [ ] TX → DIRECT_SINGLE → enable manual → STOP
- [ ] CMD logs: stop ack sent
- [ ] TX: `stop_ack_status=acked`, `ack_received` incremented

## 5. RAW test

- [ ] TX RAW tab → send test → CMD shows `TX_RAW_TEST`
- [ ] CMD RAW tab → send test → TX shows `CMD_RAW_TEST`

## 6. Bind + manual mock

- [ ] TX → Флот → Bind
- [ ] POST `/api/mode` DIRECT_SINGLE (after select + bind + pult mock)
- [ ] Enable manual, send throttle/steering
- [ ] CMD → Ручное управление: values match, `mock_only=true`

## 7. Range test

- [ ] TX → Дальностный тест → Start
- [ ] Delivery % > 0, OLED shows RANGE TEST
- [ ] CMD diag: `range_rx_count` increasing

## 8. Failsafe

- [ ] Power off CMD → TX failsafe `vehicle_lost`, manual blocked
- [ ] Power off TX → CMD failsafe `tx_lost`, link health 0

## 9. Safe mode

- [ ] CMD GPIO0 10 s → safe mode
- [ ] TX cannot send mc (block reason shown)

## 10. Link history

- [ ] `GET /api/link-history` returns samples with RSSI/SNR/health
- [ ] TX/CMD Web → Связь shows history table
