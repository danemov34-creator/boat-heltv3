# Pico 2 MLX90393 Sensor Test Plan

**Task:** M.PICO2.SENSORS.MLX90393.1  
**Stage:** Build + docs + synthetic samples (no upload in this task)

## Unit / offline tests

```powershell
python navigation/pico2_sensor_node/tests/test_mlx90393_logic.py
python commander/tests/test_pico2_sensor_parser.py
python tools/validate_export_for_argo.py
```

Covers:

- Magnitude calculation
- `pico_sensor_status` JSON schema (detected / not_detected)
- CMD parser: missing fields, `pico2_not_seen`, no heading/control flags
- Raw stream off by default (config check)

## Build verification (no flash)

```powershell
cd navigation/pico2_sensor_node
python -m platformio run -e pico2_sensor_node

cd commander
python -m platformio run -e heltec_cmd
python -m platformio run -e heltec_cmd_002

cd transmitter
python -m platformio run -e heltec_tx
```

**Do not run** `platformio upload` or `uploadfs`.

## Future hardware acceptance (combined flashing)

1. Flash Pico 2 sensor node UF2 / PIO upload (separate task).
2. Flash CMD with `ARGO_PICO2_SENSOR_ENABLED=1`.
3. Wire CJMCU-90393 → Pico I2C (GP4/GP5).
4. Wire Pico UART TX (GP8) → CMD RX (GPIO15), common GND.
5. Open Pico USB monitor, run `mag_status`:
   - `present=true`, `ok=true`, address detected
   - `samples` increasing, `age_ms` fresh
   - x/y/z and magnitude non-null
6. Move magnet nearby → magnitude or axis values change.
7. Open CMD USB monitor, run `pico_status`:
   - pico2 seen, magnetometer status ok
8. Run `sensor_status` on CMD → aggregate GPS + magnetometer.
9. NSU tool:
   ```powershell
   python tools/nsu_usb_gateway_test.py --port COM6 --mag-status BOAT-002
   python tools/nsu_usb_gateway_test.py --port COM6 --request-passport BOAT-002
   ```
10. А.Р.Г.О passport shows `sensor_status.magnetometer`.

## Pass criteria (hardware)

| Check | Expected |
|-------|----------|
| I2C detect | One of 0x18–0x1B |
| Read rate | ~1 Hz status, no UART spam |
| CMD parser | No crash on partial JSON |
| Passport | magnetometer block present |
| Safety | `used_for_heading=false`, no FC compass writes |

## Current status

**Hardware acceptance:** PENDING until combined flashing.  
**Software acceptance:** ACCEPT_WITH_FOLLOWUPS (synthetic samples, builds pass).
