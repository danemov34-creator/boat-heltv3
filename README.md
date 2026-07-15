# ARGO Heltec LoRa v0.3

Heltec WiFi LoRa 32 V3 firmware **v0.3.0-heltec** for TX and CMD roles.

## Primary role: NSU USB Serial gateway + LinkManager (M.HELTec.GATEWAY.LINKMANAGER.1)

**Default TX mode:** `GATEWAY_NSU` — laptop/НСУ А.Р.Г.О. connects via onboard Type-C COM port.

```
NSU → USB Serial → GatewayRouter → LinkManager → LinkDriver[] → CMD / fleet
```

Default link: `lora_heltec`. Policy: AUTO / MANUAL. See `docs/protocols/multi_link_gateway.md`.

- Protocol: JSON Lines on USB CDC @ 115200 (`docs/protocols/nsu_usb_gateway.md`)
- Web UI tab: **Шлюз НСУ** — uplink stats, test buttons
- PC test: `python tools/nsu_usb_gateway_test.py --port COMx --ping BOAT-001`
- `operation_mode` is **read-only** from Web UI (service AP only)

## TX control modes

Two working modes + overlays:

| Type | Values |
|------|--------|
| **Operation modes** | `GATEWAY_NSU` (Шлюз НСУ), `DIRECT_SINGLE` (Пульт одиночный) |
| **Overlays** | `service_ap_active`, `safe_mode`, `range_test_active` |

AP/Web UI is **not** an operation mode. See `docs/protocols/control_modes.md`.

## Roles

| Role | Directory | AP SSID | Build env |
|------|-----------|---------|-----------|
| TX | `transmitter/` | `ARGO_TX_XXXX` | `heltec_tx` |
| CMD | `commander/` | `BOAT_ARGO_XXXX` | `heltec_cmd`, `heltec_cmd_002` |

Password: `boatbrain123`

## Commander → ArduPilot MAVLink

Heltec CMD can read ArduPilot telemetry over UART MAVLink2 (SpeedyBee F405 V3 UART3) and send **bench-only** actuator commands from the local Web UI:

- Wiring: CMD **GPIO20 TX → R3**, **GPIO19 RX ← T3**, GND ↔ GND (GPIO17/18 = OLED I2C, not FC UART)
- Details: `docs/wiring/cmd_to_ardupilot_mavlink.md`
- Protocol: `docs/protocols/fc_mavlink_readonly.md`
- Test plan: `docs/testing/cmd_ardupilot_mavlink_test_plan.md`
- API: `GET /api/fc/status`, `POST /api/fc/reset-stats`
- **Bench actuator (local only):** `GET/POST /api/bench/*` — requires typed confirm; hard limits 10% / 3s; **no** LoRa / NSU / NAV / pult path
- Bench docs: `docs/testing/bench_actuator_test_plan.md`

## Commander ← NAV ESP32 WROOM (NavBus)

- Wiring: WROOM **GPIO25 TX → CMD GPIO33**, GND ↔ GND @ 115200  
  Docs: `docs/wiring/nav_wroom_to_commander.md`, `docs/protocols/navbus_wroom.md`
- NAV role: **telemetry only** (GPS + IMU). Does **not** control motor/rudder.
- API: `GET /api/nav/status`, `POST /api/nav/reset-stats`
- Web UI: tab **Навигация**
- Test plan: `docs/testing/nav_wroom_commander_test_plan.md`

Build CMD:

```bash
cd commander
python -m platformio run -e heltec_cmd
python -m platformio run -e heltec_cmd -t buildfs
python -m platformio run -e heltec_cmd_002
python -m platformio run -e heltec_cmd_002 -t buildfs
```

## Commander identity / passport (NSU provisioning)

- NSU assigns `vehicle_id` via `provision_vehicle_identity`
- CMD stores identity in NVS (`argo_cmd_identity`)
- API: `GET /api/identity`, `GET /api/passport`
- Docs: `docs/protocols/digital_passport_contract.md`, `docs/protocols/identity_provisioning_contract.md`

## TX12 / USB HID status: **frozen / in development**

- TX12 as USB HID **confirmed on PC** (`joy.cpl`).
- Heltec onboard Type-C is **not** a USB Host port for TX12.
- Real USB HID requires **external USB Host wiring** (ESP32-S3 D+/D-, VBUS 5V).
- **Default firmware** (`heltec_tx`, `heltec_cmd`): pult UI hidden, `control_allowed=false`, no LoRa `mc` from pult.
- **Current focus:** NSU USB gateway + LoRa link (fleet, heartbeat, ping, range test)

## Build (default)

```bash
cd transmitter
python -m platformio run -e heltec_tx
python -m platformio run -e heltec_tx -t buildfs

# Optional: USB HID real host (requires OTG/host wiring + TX12)
python -m platformio run -e heltec_tx_usbhid

cd ../commander
python -m platformio run -e heltec_cmd
python -m platformio run -e heltec_cmd -t buildfs
```

### USB HID — experimental only (not default flash)

| Env | Status | Notes |
|-----|--------|-------|
| `heltec_tx` | **default** | Pult frozen, LoRa focus |
| `heltec_tx_usbhid` | experimental | Requires external USB Host wiring + TX12 |

Experimental envs (see `docs/testing/tx12_usb_hid_backend_matrix.md`): `heltec_tx_usbhid_espusbhost2` (broken on current platform), `heltec_tx_usbhid_nativeidf` (probe only).

## Flash

**TX** (COM6):
```bash
cd transmitter
python -m platformio run -e heltec_tx -t upload --upload-port COM6
python -m platformio run -e heltec_tx -t uploadfs --upload-port COM6
```

**CMD** (COM32):
```bash
cd commander
python -m platformio run -e heltec_cmd -t upload --upload-port COM32
python -m platformio run -e heltec_cmd -t uploadfs --upload-port COM32
```

## Key API (TX)

| Endpoint | Purpose |
|----------|---------|
| `GET/POST /api/mode` | Operation mode (POST read-only in gateway) |
| `GET /api/links` | LinkManager snapshot (policy, metrics, capabilities) |
| `POST /api/links/policy` | Set AUTO/MANUAL link policy |
| `POST /api/links/config` | Per-link config (e.g. tx_power_dbm) |
| `POST /api/nsu-uplink/send-test-to-nsu` | Send test JSON line to COM |
| `GET /api/control-routing` | NSU vs pult routing |
| `POST /api/vehicle/select` | Select boat for DIRECT_SINGLE |
| `GET /api/pult/status` | Pult status (frozen: `development`) |
| `GET /api/fleet` | Fleet registry + link health |
| `GET /api/link-history` | RSSI/health history |
| `POST /api/protocol/ping` | LoRa ping |
| `POST /api/range-test/start` | Range test (link only) |
| `POST /api/safe-mode` / `clear` | Safe mode overlay |

## Safety

- **mock_only** — no motor, ESC, servo, SpeedyBee
- Safe mode blocks all control paths
- NSU and local pult cannot control simultaneously

## Documentation

See `docs/` — especially `docs/protocols/control_modes.md`, `docs/wiring/tx12_usb_hid.md`.
