# DIRECT_SINGLE — Pult to LoRa chain

**Status: frozen / in development** (M.HELTec.ROLLBACK.PULT.1)

- Code remains in tree; **UI and runtime control disabled** in default `heltec_tx`.
- POST control endpoints return `pult_feature_frozen`.
- Resume in a future task after USB Host hardware wiring.

## Flow (when re-enabled)

```
USB HID TX12 (or Web Virtual fallback)
→ PultInputManager / UsbHidPultInput
→ TX App (DIRECT_SINGLE, manual_control_enabled)
→ LoRa mc message
→ CMD (mock only)
```

## Stage 1: Web Virtual Pult (bench fallback)

For bench testing without physical hardware:

1. Select driver: `POST /api/pult/select-driver {"driver":"web_virtual"}`
2. Send input: `POST /api/pult/virtual-input {"throttle":0,"steering":0}`
3. Select boat: `POST /api/direct-single/select-vehicle {"vehicle_id":"BOAT-001"}`
4. Enable mode: `POST /api/mode {"mode":"DIRECT_SINGLE"}`
5. Enable control: `POST /api/direct-single/enable-control {"confirmed":true}`
6. Move sliders → TX auto-sends `mc` at 5 Hz

## Stage 2: USB HID TX12

1. Build with `heltec_tx_usbhid` or `-DENABLE_USB_HID_PULT=1` when host wiring ready.
2. TX12 in USB Joystick mode; Heltec TX as USB Host.
3. `POST /api/pult/select-driver {"driver":"usb_hid"}` (only if `supported=true`).
4. Tune mapping: `GET/POST /api/pult/hid-mapping`.
5. Same DIRECT_SINGLE + enable-control flow as Web Virtual.
6. Sticks → normalized axes → 5 Hz `mc`.

See [tx12_usb_hid.md](../wiring/tx12_usb_hid.md).

## LoRa message

```json
{"v":1,"t":"mc","mid":"tx-mc-123","ts":123456,"tx":"TX-001","to":"BOAT-001","thr":0,"str":0,"mode":"manual","bench":true}
```

With bind: `"token_ref":"BOAT-001"` instead of `"bench":true`.

## Config

| Flag | Default | Purpose |
|------|---------|---------|
| `kAllowUnboundDirectSingleMock` | `true` | Bench bypass bind requirement |
| `kPultInputTimeoutMs` | 500 | Input stale threshold |
| `kManualControlSendRateHz` | 5 | Auto-send rate |

## Safety blocks

- safe_mode
- range_test_active
- no selected boat / offline boat
- stale pult input (`pult_input_stale`)
- switching to GATEWAY_NSU → stop + disable

## Future drivers

- **USB HID TX12** — `usb_hid` (`ENABLE_USB_HID_PULT`, env `heltec_tx_usbhid`). See [tx12_usb_hid.md](tx12_usb_hid.md).
- **CRSF Serial** — stub `serial_crsf_ppm`.

See [pult_connection.md](../wiring/pult_connection.md).
