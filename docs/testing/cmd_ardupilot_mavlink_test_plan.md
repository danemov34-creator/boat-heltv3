# Test Plan — CMD ArduPilot MAVLink (M.HELTec.CMD.ARDUPILOT.1)

## Preconditions

- Commander firmware built: `heltec_cmd` or `heltec_cmd_002`
- SpeedyBee F405 V3 with ArduPilot
- `SERIAL3_PROTOCOL=2`, `SERIAL3_BAUD=57`, FC rebooted
- Wiring per `docs/wiring/cmd_to_ardupilot_mavlink.md` (GPIO20 TX → R3, GPIO19 RX ← T3)

## Build

```powershell
cd commander
python -m platformio run -e heltec_cmd
python -m platformio run -e heltec_cmd -t buildfs
python -m platformio run -e heltec_cmd_002
python -m platformio run -e heltec_cmd_002 -t buildfs
```

## Acceptance (no TX required)

| # | Step | Expected |
|---|------|----------|
| 1 | Open CMD Wi-Fi AP (hold button 3s) | AP SSID `BOAT_ARGO_*` |
| 2 | `GET http://192.168.4.1/api/fc/status` | JSON, `enabled=true` |
| 3 | FC off / UART disconnected | `connected=false` |
| 4 | Power FC, connect UART | Within 3 s: `connected=true`, `rx_count` increases, `heartbeat_age_ms` < 3000 |
| 5 | Web UI → **Полётный контроллер** | FC OK, telemetry fields |
| 6 | OLED page 0 | `FC:OK` / `FC:NO`, `ARM:YES/NO`, `BAT:…`, `GPS:fix/sats` |
| 7 | Disconnect UART or power off FC | After 3 s: `connected=false` |
| 8 | UI / API | No ARM, DISARM, SET MODE, motor buttons |

## Safety regression

- No new LoRa control types
- `manual_control` / motor / servo still not enabled on CMD outputs
