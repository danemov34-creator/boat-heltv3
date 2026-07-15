# Control modes test plan — TX v0.3

## Prerequisites

- TX + CMD flashed with v0.3.0-heltec
- Heartbeat link established
- AP enabled on TX (GPIO0 3 s)

## 1. AP does not force SERVICE mode

- [ ] Enable AP on TX
- [ ] `GET /api/mode`: `operation_mode=GATEWAY_NSU`, `service_ap_active=true`
- [ ] No `SERVICE` in response
- [ ] OLED shows `MODE: GATEWAY`, not SERVICE

## 2. GATEWAY_NSU with AP ON

- [ ] Web UI → **Режимы** → «Шлюз НСУ»
- [ ] `gateway_enabled=true`, `control_owner=NSU_ARGO`
- [ ] AP still ON, mode unchanged

## 3. DIRECT_SINGLE with AP ON

- [ ] Select BOAT-001 in **Флот** → «Выбрать»
- [ ] Bind BOAT-001
- [ ] Mock pult: «Подключить пульт (mock)»
- [ ] **Режимы** → «Пульт одиночный»
- [ ] `operation_mode=DIRECT_SINGLE`, `service_ap_active=true`
- [ ] `GET /api/control-routing`: `nsu_control_status=blocked: DIRECT_SINGLE active`

## 4. GATEWAY_NSU disables manual control

- [ ] Enable manual in DIRECT_SINGLE
- [ ] Switch to GATEWAY_NSU
- [ ] `manual_control_enabled=false`, stop sent

## 5. DIRECT_SINGLE blocks NSU routing

- [ ] In DIRECT_SINGLE: `gateway_accepts_nsu_commands=false`
- [ ] `fleet_routing_enabled=false`

## 6. DIRECT_SINGLE without selected boat

- [ ] Unbind, clear selection
- [ ] POST `/api/mode {"mode":"DIRECT_SINGLE"}` → 400 or block_reason=`no_selected_vehicle`

## 7. DIRECT_SINGLE without bind

- [ ] Select online boat, no bind
- [ ] Mode may enter prep state: `block_reason=bind_required`
- [ ] `POST /api/manual-control/enable` → fails

## 8. DIRECT_SINGLE without pult

- [ ] Bind + select, pult mock OFF
- [ ] `block_reason=pult_not_connected`
- [ ] Enable manual → fails

## 9. safe_mode blocks both modes

- [ ] POST `/api/safe-mode`
- [ ] `safe_mode=true`, `gateway_enabled=false`, `direct_single_enabled=false`
- [ ] POST `/api/mode {"mode":"GATEWAY_NSU"}` → fails, `block_reason=safe_mode`
- [ ] OLED: SAFE MODE / CONTROL BLOCKED

## 10. safe_mode exit

- [ ] POST `/api/safe-mode/clear`
- [ ] Control not auto-enabled
- [ ] Explicitly enable GATEWAY_NSU or DIRECT_SINGLE

## 11. range_test blocks control

- [ ] Start range test
- [ ] `range_test_active=true`, manual blocked
- [ ] Stop range test — control not auto-enabled

## 12. Mode switching clears owner

- [ ] DIRECT_SINGLE with manual → GATEWAY_NSU
- [ ] `control_owner=NSU_ARGO`, not LOCAL_PULT

## 13. OLED uses operation_mode

- [ ] GATEWAY_NSU + AP ON → OLED `MODE: GATEWAY`
- [ ] DIRECT_SINGLE + AP ON → OLED `MODE: SINGLE`
- [ ] AP state shown separately on gateway screen

## 14. API block_reason

- [ ] Each blocked state returns correct `block_reason` in `/api/mode`
- [ ] `/api/control-routing` mirrors routing flags
