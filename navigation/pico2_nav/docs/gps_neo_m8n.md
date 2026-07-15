# NEO-M8N GPS — Wiring & Troubleshooting

## Module

- **GPS:** u-blox NEO-M8N (UART NMEA output)
- **MCU:** Raspberry Pi Pico 2
- **UART:** UART0 via Arduino `Serial1`
- **Default baud:** 9600

## Wiring

| NEO-M8N | Pico 2 | Notes |
|---------|--------|-------|
| TX | GP1 (UART0 RX) | Required for read-only test |
| RX | GP0 (UART0 TX) | Optional (Pico → GPS commands) |
| GND | GND | Common ground |
| VCC | 3.3V or 5V* | Per module / breakout board |

\* Many NEO-M8N breakout boards include a 3.3V regulator and accept 5V on VCC. **Pico 2 GPIO are 3.3V only and not 5V tolerant.** If the GPS UART TX line is 5V logic, use a level shifter.

### Read-only GPS test

For initial bring-up, connect only:

1. GPS **TX** → Pico **GP1**
2. **GND** ↔ **GND**
3. **VCC** → appropriate supply

GPS **RX** may remain disconnected.

### Antenna / fix

The module needs a clear view of the sky (window or outdoors). Cold start can take several minutes indoors.

## Firmware UART config

Defined in `platformio.ini` / `nav_config.h`:

| Setting | Value |
|---------|-------|
| UART | 0 (`Serial1`) |
| TX pin | GP0 |
| RX pin | GP1 |
| Baud | 9600 |

Initialization (Earle Philhower Arduino-Pico):

```cpp
Serial1.setTX(0);
Serial1.setRX(1);
Serial1.begin(9600);
```

## Build / upload / monitor

From `navigation/pico2_nav/`:

```powershell
python -m platformio run -e pico2_nav
python -m platformio run -e pico2_nav -t upload
python -m platformio device monitor -b 115200
```

If upload fails, hold **BOOTSEL** while connecting USB, then retry upload with `picotool`.

## Expected serial behavior

1. **`nav_boot`** on power-up with `"gps_enabled":true`
2. **`gps_status`** every 1 s
3. With GPS disconnected: `gps_ok=false`, `rx_bytes=0`, `last_error="no_gps_bytes"` (after ~3 s)
4. With GPS connected: `rx_bytes` increases, `gps_ok=true`
5. Near window/outside: `sats > 0`, eventually `has_fix=true`, `valid_location=true`
6. **`nav_sensor`** carries live `gps_fix`, `sats`, `lat`, `lon` plus fake ultrasonic/baro

## Debug commands

| Command | Action |
|---------|--------|
| `gps` | Print immediate `gps_status` |
| `gps_raw_on` | Echo each NMEA sentence as JSON `gps_raw` |
| `gps_raw_off` | Stop raw echo (default) |

## LED indicators

| Pattern | Meaning |
|---------|---------|
| 1 Hz blink | Firmware alive, GPS bytes received recently |
| 0.5 Hz blink | Firmware alive, no GPS bytes (>3 s) |
| Fast blink | Internal firmware error |
| Brief fast pulse | GPS fix just acquired |

## Troubleshooting

### 1. `gps_ok=false`, `rx_bytes=0`

- Check GPS **VCC** and **GND**
- Check GPS **TX** → Pico **GP1** (not swapped for read-only test)
- Confirm baud **9600** (NEO-M8N factory default)
- If both TX/RX are wired, try swapping only if both lines are connected
- Check GPS module power LED (if present)

### 2. `gps_ok=true`, `has_fix=false`

- NMEA data is arriving but no satellite fix
- Move module near a window or outside
- Wait for cold start (can take minutes)
- Check antenna connection / active antenna power if applicable

### 3. Garbled / weird characters

- Wrong baud rate — verify 9600 on both module and firmware
- Bad wiring or loose connection
- 5V UART into 3.3V Pico pin without level shifter

### 4. Pico not visible for upload

- Use **BOOTSEL** + USB reconnect
- Confirm `upload_protocol = picotool` in `platformio.ini`
- Run `python -m platformio device list` to find COM port

### 5. `checksum_fail` increasing

- Electrical noise or baud mismatch
- Try shorter wires, common ground, ferrite if needed

## Power warning

- **Never** connect 5V logic directly to Pico 2 GPIO.
- Use module 3.3V I/O or a bidirectional level shifter.
- Verify your NEO-M8N breakout schematic before powering.

## Related files

- `include/nav_gps_neo.h` — GPS driver API
- `src/nav_gps_neo.cpp` — UART read + TinyGPSPlus parser
- `include/nav_config.h` — pins, baud, timeouts
- `platformio.ini` — build flags and TinyGPSPlus dependency
