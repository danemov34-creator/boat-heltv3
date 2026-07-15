# DIRECT_SINGLE pult test plan

## Prerequisites

- TX + CMD flashed (firmware + LittleFS)
- Heartbeat link TX ↔ CMD
- AP on TX

## Acceptance test (16 steps)

1. [ ] TX and CMD powered
2. [ ] TX fleet shows BOAT-001 online
3. [ ] TX Web UI → **Пульт одиночный**
4. [ ] Select BOAT-001 → `selected_vehicle_id=BOAT-001`
5. [ ] Select driver Web Virtual
6. [ ] Send neutral input → `pult_connected=true`, `fresh=true`
7. [ ] Enable DIRECT_SINGLE mode
8. [ ] Enable control (`confirmed:true`)
9. [ ] Move sliders (throttle/steering)
10. [ ] CMD `/api/manual-control`: `last_throttle`/`last_steering` change, `manual_control_count` grows, `mock_only=true`
11. [ ] Press STOP on TX
12. [ ] CMD: throttle=0, steering=0, `last_stop_reason=operator`
13. [ ] Stop sending input, wait >1.5 s
14. [ ] CMD: `control_timeout=true`
15. [ ] Switch TX to GATEWAY_NSU
16. [ ] `manual_control_enabled=false`, `control_owner=NSU_ARGO`, no more mc

## Driver stubs

- [ ] USB HID select → `driver_not_supported` or stub status
- [ ] Serial CRSF select → `driver_not_supported`

## Failsafe

- [ ] Stale input (>500 ms) blocks mc send on TX
- [ ] safe_mode blocks enable control
