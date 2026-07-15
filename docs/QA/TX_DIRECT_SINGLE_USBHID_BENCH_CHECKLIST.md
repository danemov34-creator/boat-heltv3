# TX DIRECT_SINGLE — USB HID Bench Checklist (TX12)

Task: **TX.DIRECT_SINGLE.PULT.2**  
Date: 2026-07-11  
Scope: **Detection only** — no manual control, no LoRa mc, no motor/servo.

Related: [TX_DIRECT_SINGLE_PULT_DETECTION_AUDIT.md](./TX_DIRECT_SINGLE_PULT_DETECTION_AUDIT.md), [tx12_usb_hid.md](../wiring/tx12_usb_hid.md)

---

## A. Подготовка

- [ ] Прошить **`heltec_tx_usbhid`** (не default `heltec_tx`)
- [ ] Прошить LittleFS: `python -m platformio run -e heltec_tx_usbhid -t buildfs` + `uploadfs`
- [ ] USB Host/OTG wiring на ESP32-S3 (D+/D-, не programming port)
- [ ] VBUS 5V на пульт (если требуется вашей схемой)
- [ ] Общий GND Heltec ↔ TX12
- [ ] TX от АКБ или bench supply (не только USB serial к ПК)
- [ ] TX12 в режиме **USB Joystick** (EdgeTX)

---

## B. Проверка TX12 на ПК

- [ ] TX12 подключён к ПК по USB
- [ ] Win+R → `joy.cpl` → TX12 виден как game controller
- [ ] Оси/кнопки двигаются в properties
- [ ] Если не HID — исправить EdgeTX до подключения к Heltec

---

## C. Проверка Heltec (device port)

- [ ] Heltec Type-C к ПК → определяется как **COM/device** (serial)
- [ ] Это **не** host-порт для TX12
- [ ] Прямой кабель TX12 ↔ Heltec Type-C **не работает** (оба device)

---

## D. Проверка USB Host (bench)

1. TX12 → **USB Host** сторона Heltec (OTG wiring)
2. TX от АКБ, AP: удержать кнопку 3 с → `ARGO_TX_XXXX`
3. Web UI → вкладка **Пульт** / DIRECT_SINGLE
4. Проверить драйвер: **`usb_hid`** (auto на `heltec_tx_usbhid`)
5. `GET /api/pult`:

```json
{
  "connected": true,
  "interface": "usb_hid",
  "driver": "usb_hid",
  "available": true,
  "report_count": 123,
  "control_allowed": false,
  "detection_phase_only": true
}
```

6. Двигать стики TX12 → `report_count` растёт, `input_age_ms` < 500
7. OLED (DIRECT_SINGLE, page rotate):
   - `Pult: OK  IN:USB HID`
   - `Rpt:N  CTRL:LOCK`

---

## E. Expected result

| Field | Expected |
|-------|----------|
| `connected` | `true` when HID reports flow |
| `report_count` | Increases with stick movement |
| `control_allowed` | **always false** |
| `detection_phase_only` | **true** |
| LoRa `mc` | **not sent** |
| OLED | `Pult: OK`, `CTRL:LOCK` |

---

## F. Failure cases

| Symptom | Likely cause |
|---------|--------------|
| `usb_host_not_available` | Flashed `heltec_tx` instead of `heltec_tx_usbhid` |
| `pult_not_connected` | No VBUS, wrong cable, device port not host |
| `driver_not_selected` | Switched to Web Virtual on usbhid firmware |
| `report_count` = 0 | TX12 not in USB Joystick mode |
| TX12 OK on PC, not on Heltec | Host wiring / VBUS / D+/D- |
| `connected=true` but stale | Reports stopped; check cable/power |

---

## G. Build verification

```bash
cd transmitter
python -m platformio run -e heltec_tx
python -m platformio run -e heltec_tx -t buildfs
python -m platformio run -e heltec_tx_usbhid
python -m platformio run -e heltec_tx_usbhid -t buildfs

cd ../commander
python -m platformio run -e heltec_cmd
```

---

## H. Test matrix (manual / future automated)

| Case | Expected |
|------|----------|
| `heltec_tx_usbhid` | `drivers.usb_hid` available |
| `heltec_tx` default | `usb_hid` unavailable, warning in UI |
| Detection phase | `control_allowed=false` always |
| Reports increase | No LoRa manual_control emitted |
| DIRECT_SINGLE + pult connected | Control still blocked |
| OLED | Pult OK/NO, CTRL LOCK |

---

## I. Flash commands (reference)

```bash
cd transmitter
python -m platformio run -e heltec_tx_usbhid -t upload --upload-port COM6
python -m platformio run -e heltec_tx_usbhid -t uploadfs --upload-port COM6
```

Replace `COM6` with your port.
