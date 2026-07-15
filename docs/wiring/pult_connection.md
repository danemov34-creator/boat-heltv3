# Pult connection — wiring & drivers

## Stage 1: Web Virtual Pult (bench fallback)

No physical wiring. Use TX Web UI tab **Пульт одиночный**:

- Sliders → `POST /api/pult/virtual-input`
- Driver: `web_virtual` (default, always supported)

## Stage 2: USB HID TX12

Driver: `usb_hid` — real or stub via compile flag.

| Build | Flag | Behavior |
|-------|------|----------|
| `heltec_tx` (default) | `ENABLE_USB_HID_PULT=0` | Stub — `supported=false`, honest status |
| `heltec_tx_usbhid` | `ENABLE_USB_HID_PULT=1` | EspUsbHost — enumerate TX12, parse HID reports |

See [tx12_usb_hid.md](tx12_usb_hid.md) for EdgeTX setup and host wiring.

## Stage 3 (future): Serial CRSF/PPM/SBUS

Driver: `serial_crsf_ppm` — **stub**.

| Interface | Use case |
|-----------|----------|
| USB HID joystick | RadioMaster TX12 USB Joystick |
| Trainer PPM | PPM sum signal |
| CRSF serial | Crossfire/ELRS module |
| SBUS serial | FrSky/SBUS receiver |

## Verification

```
GET /api/pult/status
GET /api/direct-single
```

Required for control: `fresh=true`, `selected_vehicle_online=true`. USB HID also needs `connected=true` when driver is `usb_hid`.

## Safety

- No motor, servo, or SpeedyBee connections in v0.3
- CMD is mock_only — receives and displays only
