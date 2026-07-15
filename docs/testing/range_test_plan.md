# Range test plan — v0.3

## Purpose

Measure LoRa link delivery ratio at distance without manual control traffic.

## Setup

1. Flash TX + CMD v0.3.0
2. Verify heartbeat link works
3. **Do not** enable manual control during test

## Procedure

1. TX Web UI → **Шлюз** → verify GATEWAY (or switch to RANGE via **Дальностный тест** → Start)
2. `POST /api/range-test/start` or UI button **Старт**
3. Wait 30–60 s at close range → delivery % should be **> 90%**
4. Move boards apart incrementally
5. Watch delivery %, RSSI, SNR degrade
6. **Стоп** when done
7. **Сброс** to clear counters

## Messages

**TX → CMD** (every 1 s):
```json
{"v":1,"t":"rng","mid":"tx-rng-12","seq":12,"ts":123456}
```

**CMD → TX**:
```json
{"v":1,"t":"rng_ack","mid":"boat-rng-12","ack":"tx-rng-12","seq":12,"ts":123500,"rssi":-88,"snr":7.5}
```

## Metrics (`GET /api/range-test`)

| Field | Description |
|-------|-------------|
| `sent` | Packets transmitted |
| `received` | `rng_ack` received |
| `lost` | sent − received |
| `delivery_percent` | received / sent × 100 |
| `best_rssi` / `worst_rssi` | Range of RSSI |
| `test_duration_sec` | Elapsed time |

## OLED

| Role | Display |
|------|---------|
| TX | RANGE TEST, RX %, RSSI/SNR, LOST |
| CMD | Range RX in Связь tab (`range_rx_count`) |

## Notes

- Range test uses **LOW** priority — will be dropped if queue full
- Switching to GATEWAY stops range test automatically
- Safe mode blocks range test start
