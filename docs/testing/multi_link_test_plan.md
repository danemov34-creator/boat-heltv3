# Multi-link gateway — test plan

## Web UI

1. Tab **Связь** → **Каналы связи**
2. `lora_heltec` available, health > 0 when LoRa up
3. Stubs `nrf24_stub`, `wifi_mesh_stub`, `future_radio_stub` — unavailable / development
4. Policy AUTO → active = lora_heltec
5. Policy MANUAL + primary lora_heltec → ping works
6. TX power 14–17 dBm on lora_heltec applies
7. Config on stub → `capability_not_supported`

## NSU script

```powershell
python tools/nsu_usb_gateway_test.py --port COMx --get-links
python tools/nsu_usb_gateway_test.py --port COMx --set-policy MANUAL --link lora_heltec
python tools/nsu_usb_gateway_test.py --port COMx --set-power lora_heltec 17
python tools/nsu_usb_gateway_test.py --port COMx --get-link-history lora_heltec
python tools/nsu_usb_gateway_test.py --port COMx --ping BOAT-001 --link lora_heltec
```

## API

- `GET /api/links`
- `POST /api/links/policy` `{"mode":"MANUAL","primary":"lora_heltec"}`
- `POST /api/links/config` `{"link":"lora_heltec","tx_power_dbm":17}`

## Safety

- `mc` / manual_control → `control_disabled`

## Build

```powershell
cd transmitter && python -m platformio run -e heltec_tx && python -m platformio run -e heltec_tx -t buildfs
cd ../commander && python -m platformio run -e heltec_cmd && python -m platformio run -e heltec_cmd -t buildfs
```
