# Test plan — NAV WROOM ↔ Commander

## Setup

1. Flash Commander (`heltec_cmd` or `heltec_cmd_002`) + filesystem.
2. Flash `navigation/esp32_troyka_imu` (NavBus TX GPIO25 @ 115200).
3. Wire: WROOM TX GPIO25 → CMD GPIO33; GND ↔ GND.

## Acceptance

1. Open CMD AP Web UI → **Навигация** or `GET /api/nav/status`.
2. `connected=true` within a few seconds of `nav_hb`.
3. `rx_count` increases.
4. GPS `fix` / `sats` / `lat` / `lon` visible (indoors fix may be 0 — sats/bytes still OK).
5. IMU `yaw_deg` (and roll/pitch) visible; `imu_ok` when mag OK.
6. Disconnect WROOM TX → within **>3000 ms** `connected=false`.
7. OLED page 0: `NAV:OK GPS:<n> IMU:OK` when connected.

## Negative checks

- Wrong baud → parse errors / no connect.
- GPS UART (16/17) used for NavBus by mistake → GPS and NavBus both broken.

## Logs (no per-packet spam)

- `navbus_connected`
- `navbus_lost`
- `navbus_parse_error`
