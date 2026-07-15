# NSU USB Serial gateway — test plan

## Prerequisites

- TX flashed: `heltec_tx` + LittleFS
- CMD flashed: `heltec_cmd` + LittleFS
- TX connected to laptop via onboard Type-C (COM port visible)
- Optional: TX AP for Web UI diagnostics

## 1. Web UI / mode

1. Open TX Web UI → **Главная**: `operation_mode=GATEWAY_NSU`, gateway enabled
2. **Шлюз НСУ**: enabled, usb_protocol_mode=true, debug_logs_on_usb_serial=false
3. POST `/api/mode` → 403 `operation_mode_read_only`

## 2. NSU uplink status

`GET /api/nsu-uplink/status`:

- `enabled=true`
- `transport=usb_serial`
- `protocol=json_lines_v0`

## 3. Ping loop (PC)

```powershell
python tools/nsu_usb_gateway_test.py --port COMx --ping BOAT-001
```

Expected:

1. TX routes ping over LoRa
2. CMD replies `pong`
3. Laptop receives JSON Line `pong` with `ack` = NSU mid

## 4. Invalid JSON

Send `{not json` → TX increments `parse_errors`, laptop receives `reason=invalid_json`

## 5. Forbidden control

Send `t=mc` or `manual_control` → `command_rejected`, `control_disabled`, no LoRa mc

## 6. Fleet / heartbeat

CMD `veh_hb` → fleet updates in Web UI; NSU listener may receive `vehicle_seen`

## 7. OLED

```
A.R.G.O. TX
MODE: GATEWAY
USB: NSU / RX / ERR
LoRa:OK/NO
Fleet:N [ROUTE:OK]
```

## 8. Build

```powershell
cd transmitter
python -m platformio run -e heltec_tx
python -m platformio run -e heltec_tx -t buildfs
cd ../commander
python -m platformio run -e heltec_cmd
python -m platformio run -e heltec_cmd -t buildfs
```
