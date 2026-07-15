# Test Plan — Identity Provisioning (M.HELTec.PASSPORT.1)

## Build

```powershell
cd commander
python -m platformio run -e heltec_cmd_002
cd ..\transmitter
python -m platformio run -e heltec_tx
```

## Tool commands

```powershell
python tools/nsu_usb_gateway_test.py --port COM_TX --identity-status
python tools/nsu_usb_gateway_test.py --port COM_TX --request-passport-unknown --hardware-uid esp32-70af09d38c34
python tools/nsu_usb_gateway_test.py --port COM_TX --provision-id BOAT-002 --hardware-uid esp32-70af09d38c34 --display-name "Лодка 2"
python tools/nsu_usb_gateway_test.py --port COM_TX --request-passport BOAT-002
python tools/nsu_usb_gateway_test.py --port COM_TX --unsafe-reject-test
```

## Acceptance

| Step | Expected |
|------|----------|
| Unassigned CMD online | `device_identity_unknown` or `vehicle_seen` with `identity_state=UNASSIGNED` |
| Request passport (unknown) | `passport_snapshot`, `vehicle_id=null` |
| Provision | `vehicle_identity_ack ok=true`, persisted |
| Request passport (assigned) | `vehicle_id=BOAT-002`, same `hardware_uid` |
| Reboot CMD | ID persists |
| Unsafe mc | `command_rejected` |

Hardware UID from CMD: `GET http://192.168.4.1/api/identity`
