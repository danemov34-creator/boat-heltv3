# RadioMaster TX12 USB HID → Heltec TX USB Host

**Status: frozen / in development**

- TX12 USB HID **confirmed on PC** (`joy.cpl`).
- Default firmware: **no pult control**, UI hidden.
- Experimental: `heltec_tx_usbhid` — requires **external USB Host wiring** (not onboard Type-C).

## Goal (future)



RadioMaster TX12 in **USB Joystick** mode → USB cable / OTG / host wiring → Heltec TX as **USB Host** → `UsbHidPultInput` → `DIRECT_SINGLE` → LoRa `mc` → CMD mock receive.



**Mock only:** no motor, no servo, no SpeedyBee.



## PC precheck (TX12 side)



**PASSED** — TX12 confirmed as USB HID joystick on Windows (sticks/buttons visible in `joy.cpl`).



EdgeTX side is working; remaining work is on **Heltec TX**: USB Host hardware path, `heltec_tx_usbhid` firmware, raw report receive, HID mapping.



### Windows verification steps



1. Connect TX12 to PC via USB.

2. On TX12 select **USB Joystick** (not Storage, not Serial/VCP).

3. Win+R → `joy.cpl` → verify TX12 appears as game controller.

4. Open controller properties → verify sticks move axes and buttons register.

5. If PC does not see a joystick, Heltec will not see HID either — fix EdgeTX mode first.



### Expected EdgeTX mode



| Setting | Value |

|---------|-------|

| USB mode | **USB Joystick** |

| Profile | Classic / Gamepad first |

| Avoid | USB Storage, USB Serial (VCP) |



## Hardware host requirements



Heltec TX must act as **USB Host** for the external TX12 device.



| Requirement | Detail |

|-------------|--------|

| Host role | ESP32-S3 USB peripheral in host mode — not the programming/serial port alone |

| D+/D- wiring | OTG/host path to ESP32-S3 USB pins |

| VBUS 5V | Host may need to supply VBUS; TX12 may need external power depending on wiring |

| Two devices | Cannot connect two USB devices without a host — Heltec must be host, TX12 device |

| No host path | If hardware host wiring is missing, software backend will never see TX12 |



See also [heltec_wifi_lora_32_v3.md](heltec_wifi_lora_32_v3.md) and [pult_connection.md](pult_connection.md).



## Heltec-side checklist



1. TX12 visible on PC as joystick (`joy.cpl`) — **done**.

2. Build and flash `heltec_tx_usbhid` (not default `heltec_tx` stub).

3. `/api/pult/status` shows:

   - `supported=true`

   - `host_enabled=true`

   - `implementation=espusbhost1` (not `stub`)

4. Connect TX12 to Heltec via USB Host/OTG wiring + VBUS as required.

5. Verify on connect:

   - `connected=true` (or device events / status `OK`)

   - `report_count` increases when moving sticks

   - `last_report_hex` changes

6. Only after reports flow — tune HID mapping (`/api/pult/hid-mapping`).



## Firmware builds



| Env | Flags | Result |

|-----|-------|--------|

| `heltec_tx` | `ENABLE_USB_HID_PULT=0`, stub backend | Safe default — USB HID reports `usb_host_not_enabled` |

| `heltec_tx_usbhid` | `ENABLE_USB_HID_PULT=1`, EspUsbHost **1.0.1** | Real USB Host — raw HID reports |



Backend matrix: [tx12_usb_hid_backend_matrix.md](../testing/tx12_usb_hid_backend_matrix.md).



```bash

cd transmitter

python -m platformio run -e heltec_tx_usbhid

python -m platformio run -e heltec_tx_usbhid -t buildfs

```



## Check on device



1. Web UI → **Пульт одиночный** → USB HID TX12 card.

2. `GET /api/pult/status` — `drivers[]` entry `usb_hid`:

   - `backend`, `backend_version`, `build_env`

   - `supported`, `host_enabled`, `connected`, `fresh`

   - `report_count`, `last_report_hex`, `axes_raw`, `normalized`

3. `POST /api/pult/select-driver {"driver":"usb_hid"}` when supported.

4. DIRECT_SINGLE + enable control → CMD `/api/manual-control` (mock).



## Fallback



- **Web Virtual Pult** — always available (`heltec_tx` stub build).

- **CRSF Serial** — future (`serial_crsf_ppm` stub).

## TX12 shows USB mode but Heltec sees no device

If TX12 displays USB connection options when plugged into Heltec, **VBUS is likely present** but Heltec may still report `connected=false`.

| Check | Action |
|-------|--------|
| D+ | ESP32-S3 **GPIO20** |
| D- | ESP32-S3 **GPIO19** |
| GND | Common ground required |
| Port | External host wiring — **not** onboard Type-C |
| Cable | Data-capable, not charge-only |
| API | `GET /api/usb-host/status` → `events.usb_connect`, `diagnosis` |
| USB events = 0 | Data line / wiring issue |
| Device events > 0, reports = 0 | HID mode or parser issue |

See [TX_USBHOST_TX12_BENCH_CHECKLIST.md](../QA/TX_USBHOST_TX12_BENCH_CHECKLIST.md) section I.


