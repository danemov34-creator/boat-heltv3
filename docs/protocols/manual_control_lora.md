# Manual control over LoRa (mock) — v0.3

## Operation mode requirement

Manual control (`mc`) is only available in **`DIRECT_SINGLE`** mode with:
- Selected vehicle online
- Bind complete (`bind_state=BOUND`)
- Pult connected
- Not in safe_mode or range_test

Switch to DIRECT_SINGLE:
```
POST /api/mode  {"mode":"DIRECT_SINGLE"}
```

Switching to **GATEWAY_NSU** auto-disables manual control and sends `stop`.

## Messages

### `mc`
```json
{"v":1,"t":"mc","mid":"tx-200","ts":123456,"to":"BOAT-001","thr":500,"str":-200,"mode":"manual","bind":"BOAT-001"}
```

### `stop`
```json
{"v":1,"t":"stop","mid":"tx-201","ts":123456,"to":"BOAT-001","reason":"operator"}
```

## Workflow

1. **Флот** → Выбрать лодку
2. **Флот** → Bind
3. **Режимы** → Подключить пульт (mock) → Пульт одиночный
4. **Одиночное управление** → Включить → отправить mc
5. STOP → ACK expected

## NSU exclusivity

In DIRECT_SINGLE, NSU control commands are blocked:
```
GET /api/control-routing
→ nsu_control_status: "blocked: DIRECT_SINGLE active"
```

## CMD behavior

Unchanged: mock_only, ack on stop, failsafe tx_lost.
