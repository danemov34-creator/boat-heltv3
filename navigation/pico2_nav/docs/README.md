# NAV-MCU — Raspberry Pi Pico 2 (NAV.PICO2.GPS.1)

Standalone navigation MCU firmware with **NEO-M8N GPS over UART** and fake ultrasonic/baro sensors.

## Role

| Item | Value |
|------|-------|
| Board | Raspberry Pi Pico 2 |
| Firmware | `nav-pico2-v0.2-gps` |
| Nav ID | `NAV-001` |
| Vehicle (logical) | `BOAT-001` |
| Transport | USB Serial JSON Lines @ 115200 |
| GPS | u-blox NEO-M8N, UART NMEA @ 9600 |

## Scope (v0.2)

- Real GPS via UART0 (GP0 TX / GP1 RX) + TinyGPSPlus parser
- Fake ultrasonic / baro telemetry (oscillating values)
- Periodic `nav_hb`, `nav_status`, `gps_status`, `nav_sensor`, `obstacle_summary`
- Debug commands: `help`, `status`, `ping`, `gps`, `gps_raw_on`, `gps_raw_off`, `reset_stats`
- LED: 1 Hz with GPS bytes, 0.5 Hz without, fast blink on error, brief fast pulse on fix

## Not in scope

- Commander / NavBus link
- Real ultrasonic / baro / LiDAR hardware
- Avoidance, autonomy, mission control
- ArduPilot or motor/servo commands

## Architecture

```
main.cpp          → setup/loop entry
nav_app           → scheduling, LED, command dispatch
nav_protocol      → JSON envelope + message builders
nav_serial        → USB TX/RX line I/O
nav_gps_neo       → NEO-M8N UART reader + TinyGPSPlus
nav_fake_sensors  → oscillating fake ultrasonic/baro readings
```

See [gps_neo_m8n.md](gps_neo_m8n.md) for wiring and troubleshooting.

## Build

```powershell
cd C:\Users\Home\Desktop\boat-heltec\navigation\pico2_nav
python -m platformio run -e pico2_nav
```

## Upload

Hold **BOOTSEL** if picotool cannot find the device in normal mode:

```powershell
python -m platformio run -e pico2_nav -t upload
```

## Monitor

```powershell
python -m platformio device monitor -b 115200
```

## Expected output

Boot line:

```json
{"v":1,"src":"nav","dst":"debug","t":"nav_boot","p":{"nav_id":"NAV-001","vehicle_id":"BOAT-001","board":"pico2","fw":"nav-pico2-v0.2-gps","fake_sensors":true,"gps_enabled":true}}
```

Periodic messages:

| Interval | Type |
|----------|------|
| 1 s | `nav_hb` |
| 2 s | `nav_status` |
| 1 s | `gps_status` |
| 1 s | `nav_sensor` |
| 1 s | `obstacle_summary` |

### GPS disconnected (no UART bytes)

```json
{"v":1,"src":"nav","dst":"debug","t":"gps_status","p":{"enabled":true,"gps_ok":false,"has_fix":false,"valid_location":false,"fix":0,"sats":0,"rx_bytes":0,"last_error":"no_gps_bytes"}}
```

### GPS connected, no fix yet

```json
{"v":1,"src":"nav","dst":"debug","t":"gps_status","p":{"enabled":true,"gps_ok":true,"has_fix":false,"valid_location":false,"fix":0,"sats":0,"rx_bytes":1234,"sentences":12,"checksum_fail":0}}
```

### GPS with fix

```json
{"v":1,"src":"nav","dst":"debug","t":"gps_status","p":{"enabled":true,"gps_ok":true,"has_fix":true,"valid_location":true,"fix":3,"sats":10,"hdop":1.2,"lat":55.1234567,"lon":37.1234567,"alt_m":180.5,"speed_kmph":0.1,"course_deg":0.0}}
```

`nav_sensor` includes real GPS fields merged with fake ultrasonic/baro:

```json
{"v":1,"src":"nav","dst":"debug","t":"nav_sensor","p":{"gps_fix":3,"sats":10,"lat":55.1234567,"lon":37.1234567,"front_m":2.50,"left_m":1.80,"right_m":3.20,"baro_hpa":1013.2,"temp_c":24.0}}
```

## Debug commands

| Command | Response |
|---------|----------|
| `help` | `nav_help` with command list |
| `status` | immediate `nav_status` |
| `ping` | `nav_pong` with `"ack":"debug-ping"` |
| `gps` | immediate `gps_status` |
| `gps_raw_on` | enable NMEA echo as `gps_raw` JSON lines |
| `gps_raw_off` | disable raw NMEA echo |
| `reset_stats` | clears counters, sends `nav_status` |

Raw NMEA example (when `gps_raw_on`):

```json
{"v":1,"src":"nav","dst":"debug","t":"gps_raw","p":{"line":"$GNGGA,..."}}
```

## Safety

Read-only telemetry and debug only. No propulsion, no FC commands, no autonomy.

## PlatformIO notes

- **Platform:** `maxgerhardt/platform-raspberrypi`
- **Board:** `rpipico2` (Pico 2 / RP2350)
- **Core:** `earlephilhower`
- **Upload:** `picotool`
- **GPS library:** `mikalhart/TinyGPSPlus`
