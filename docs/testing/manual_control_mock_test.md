# Manual control mock test — v0.3

## Prerequisites

- Heartbeat link TX ↔ CMD established
- TX firmware v0.3.0

## Steps

1. **Fleet visible**: TX → Флот shows BOAT-001 online
2. **Bind**: Click Bind on BOAT-001
3. **Mode SINGLE**: TX → Шлюз → «Одиночное управление» OR `POST /api/mode {"mode":"SINGLE"}`
4. **Enable**: Одиночное управление → «Включить»
5. **Send**: throttle=500, steering=-200 → «Отправить»
6. **Verify CMD**: Ручное управление tab shows values, `mock_only=true`, motor/servo=false
7. **Rate limit**: rapid sends → some dropped (`dropped_count` increases)
8. **Timeout**: wait >1.5 s without mc → CMD `control_timeout=true`
9. **STOP**: TX STOP button → CMD `last_stop_reason=operator`, TX `stop_ack_status=acked`
10. **Gateway switch**: TX → Шлюз → «Включить шлюз» → manual disabled, mode=GATEWAY
11. **Safe mode**: TX safe mode → mc blocked with reason in UI
12. **Failsafe**: power off CMD → TX `failsafe_vehicle_lost`, manual blocked

## Expected API

```
GET /api/manual-control
{
  "enabled": true,
  "mock_only": true,
  "sent_count": N,
  "dropped_count": M,
  "stop_ack_status": "acked",
  "block_reason": ""
}
```

## Safety confirmation

- No GPIO changes on motor/ESC pins
- CMD `motor_output=false`, `servo_output=false` always
