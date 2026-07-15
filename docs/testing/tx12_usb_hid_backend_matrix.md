# TX12 USB HID backend compatibility matrix

Tested on **PlatformIO espressif32 7.0.1**, **Heltec WiFi LoRa 32 V3**, Arduino framework.

| Backend | Library / framework | Version / pin | Env | Compile | Error summary | Notes |
|---------|---------------------|---------------|-----|---------|---------------|-------|
| **stub** | none | n/a | `heltec_tx` | **SUCCESS** | — | Default safe build. `ENABLE_USB_HID_PULT=0`, `USB_HID_BACKEND_STUB=1`. |
| **espusbhost** | EspUsbHost 1.x (GitHub zip) | `1.0.1` zip | `heltec_tx_usbhid` | **SUCCESS** | — | Primary real backend. Raw HID interrupt IN reports via ESP-IDF `usb_host` + EspUsbHost 1.x base class. |
| **espusbhost2** | EspUsbHost 2.x | `2.1.2` registry | `heltec_tx_usbhid_espusbhost2` | **FAILED** | `usb_device_info_t.parent`, `usb_host_get_config_desc`, `usb_host_free_config_desc`, `hostConfig.peripheral_map` missing | Requires newer ESP-IDF USB host API than bundled in espressif32 7.0.x Arduino. |
| **native_idf** | ESP-IDF `usb_host.h` probe | Arduino SDK | `heltec_tx_usbhid_nativeidf` | **SUCCESS** (unsupported runtime) | `usb/hid_host.h` not available | Compiles probe backend; runtime `supported=false`, status `native_idf_headers_unavailable`. Full native HID host not in current Arduino bundle. |

## Selected backend for production USB HID env

`heltec_tx_usbhid` → **espusbhost 1.0.1** (GitHub archive pin):

```ini
lib_deps =
  https://github.com/tanakamasayuki/EspUsbHost/archive/refs/tags/1.0.1.zip
build_flags =
  -DENABLE_USB_HID_PULT=1
  -DUSB_HID_BACKEND_ESPUSBHOST=1
```

## Implementation names in API

| Build | `implementation` | `backend` | `backend_version` |
|-------|------------------|-----------|-------------------|
| `heltec_tx` | `stub` | `stub` | `n/a` |
| `heltec_tx_usbhid` | `espusbhost1` | `espusbhost` | `1.0.1` |
| `heltec_tx_usbhid_nativeidf` | `native_idf` | `native_idf` | `probe` |

## Re-test commands

```bash
cd transmitter
python -m platformio run -e heltec_tx
python -m platformio run -e heltec_tx_usbhid
python -m platformio run -e heltec_tx_usbhid_espusbhost2
python -m platformio run -e heltec_tx_usbhid_nativeidf
```
