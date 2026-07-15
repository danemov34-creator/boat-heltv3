# TX12 USB HID test plan

**Status: frozen / in development** — default builds focus on LoRa link (see README). Pult UI removed from main menu.

## Stage 1 — Default build (`heltec_tx`)

1. Build: `python -m platformio run -e heltec_tx`
2. Flash TX + LittleFS.
3. Web UI: no **Пульт одиночный** tab; pult block in **Диагностика** / **Настройки** shows `development`.
4. `GET /api/pult/status` → `status=development`, `control_allowed=false`.
5. `POST /api/pult/select-driver` → `error=pult_feature_frozen`, `control_allowed=false`.
6. No LoRa `mc` from pult paths.

## Stage 2 — Real USB HID build (`heltec_tx_usbhid`, experimental)

Backend: **EspUsbHost 1.0.1** (see [tx12_usb_hid_backend_matrix.md](tx12_usb_hid_backend_matrix.md)).

**PC precheck:** TX12 confirmed on Windows via `joy.cpl` — EdgeTX USB Joystick OK.

1. Build: `python -m platformio run -e heltec_tx_usbhid`
2. Wire Heltec TX as USB Host to TX12 (USB Joystick mode).
3. `GET /api/pult/status`:
   - `usb_hid_compiled=true`, `usb_host_enabled=true`
   - `usb_hid.supported=true` after host init
4. Connect TX12; verify `connected=true`, `report_count` increases.
5. Move sticks; verify `last_report_hex` and `axes_raw` change.
6. Adjust mapping via `POST /api/pult/hid-mapping`; save and verify normalized throttle/steering.
7. Select `usb_hid` driver, boat `BOAT-001`, enable DIRECT_SINGLE + control.
8. CMD `/api/manual-control` shows throttle/steering changes (mock).
9. Unplug TX12 → TX blocks with `pult_input_lost` / stale; CMD times out to neutral.

## API checks

| Check | Expected |
|-------|----------|
| Stub compile | No crash, honest unsupported status |
| Unsupported select | `driver_not_supported` + `reason` |
| HID normalize 8-bit | center→0, min→-1000, max→+1000 |
| Invert throttle | inverted normalized value |
| Stale input | `manual_control` blocked, `pult_input_stale` |
| Disconnect | `manual_control_enabled=false`, STOP sent |
| OLED usb_hid | `USB: OK` / `NO HOST` / `NO DEV` / `STALE` |

## Stage 3 — Deep USB Host diagnostics (TX.USBHOST.3, detection-only)

1. Web UI tabs: **Флот** (fleet registry only) vs **Пульт одиночный** (DIRECT_SINGLE + USB Host).
2. `GET /api/usb-host/status` — clean host diagnostics without pult manager noise.
3. Verify counters increment on plug/unplug: `usb_connect_event_count`, `device_connected_event_count`.
4. Move sticks → `hid_report_callback_count` and `raw_report_count` increase.
5. `diagnosis` transitions: `host_ok_no_device` → `reports_ok` when working.
6. `POST /api/usb-host/reset-stats` clears counters without reboot.
7. Web UI logs show: `usb_host_begin_ok`, `usb_device_connected`, `usb_hid_report_received`, etc.
8. **No** manual_control / LoRa mc on this stage (`control_allowed=false`).

## Manual acceptance (summary)

See task M.HELTec.TX12.USBHID.1 sections A/B in project spec.
