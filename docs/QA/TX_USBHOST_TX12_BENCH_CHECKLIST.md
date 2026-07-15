# TX USB Host — TX12 Bench Checklist

Task: **TX.USBHOST.1**  
Date: 2026-07-11  
Scope: **Detection + HID reports only** — no manual control, no LoRa mc, no motor/servo.

Related: [TX_USBHOST_HARDWARE_PATH_AUDIT.md](./TX_USBHOST_HARDWARE_PATH_AUDIT.md), [tx12_usb_hid.md](../wiring/tx12_usb_hid.md)

---

## A. Проверка TX12 на ПК

1. Подключить TX12 к Windows по USB.
2. Win+R → `joy.cpl`.
3. Убедиться, что TX12 виден как **HID / gamepad**.
4. Подвигать стики — оси и кнопки меняются в properties.
5. Если не HID — переключить EdgeTX в **USB Joystick** до подключения к Heltec.

**Expected:** PASSED (already confirmed in project docs).

---

## B. Проверка TX default port (Type-C)

1. Подключить Heltec TX к ПК по onboard Type-C.
2. Если TX определяется как **COM / serial** — это **device** path (flash/monitor).
3. Этот порт **не доказывает** USB Host capability.
4. Прямой кабель TX12 ↔ Heltec Type-C **не работает** (оба device).

---

## C. USB Host hardware

1. Подключить TX12 к **Host-порту / Host-пинам** ESP32-S3 (OTG wiring).
2. Убедиться, что TX подаёт **VBUS 5V** на устройство.
3. Убедиться, что **GND общий** (Heltec ↔ host connector ↔ TX12).
4. Проверить, что **нет обратного питания** в ПК / USB-UART.
5. Использовать правильный **OTG / Host** кабель или adapter (не charge-only).
6. Питание TX от **АКБ / bench supply** (не только USB serial к ПК).

---

## D. Firmware

1. Собрать и прошить **`heltec_tx_usbhid`**:

```bash
cd transmitter
python -m platformio run -e heltec_tx_usbhid
python -m platformio run -e heltec_tx_usbhid -t upload
python -m platformio run -e heltec_tx_usbhid -t buildfs
python -m platformio run -e heltec_tx_usbhid -t uploadfs
```

2. Открыть Web UI (AP: удержать кнопку 3 с → `ARGO_TX_XXXX`).
3. Вкладка **Пульт** → блок **USB Host пульта**.
4. Выбрать driver **`usb_hid`** (auto на `heltec_tx_usbhid`).
5. Проверить `GET /api/pult/status` и `GET /api/pult`.

**Expected when connected:**

```json
{
  "connected": true,
  "available": true,
  "interface": "usb_hid",
  "driver": "usb_hid",
  "device_vid": "xxxx",
  "device_pid": "yyyy",
  "report_count": 152,
  "last_report_ms": 123456,
  "last_seen_ms": 123456,
  "last_report_size": 64,
  "axis_count": 4,
  "button_count": 16,
  "host_power": "on",
  "vbus_present": true,
  "control_allowed": false,
  "detection_phase_only": true
}
```

6. Двигать стики → `report_count` растёт, `last_seen_ms` / `last_report_ms` обновляются.
7. OLED (DIRECT_SINGLE):
   - `A.R.G.O. TX` / `MODE: SINGLE`
   - `IN:USB HID Pult:OK`
   - `Rpt:N CTRL:LOCK`

**When not connected:**

```json
{
  "connected": false,
  "available": true,
  "interface": "usb_hid",
  "driver": "usb_hid",
  "report_count": 0,
  "last_error": "device_not_attached",
  "control_allowed": false,
  "detection_phase_only": true
}
```

---

## E. Web UI — USB Host пульта

| Field | Expected |
|-------|----------|
| Прошивка | `heltec_tx_usbhid` |
| USB Host | доступен |
| Драйвер | `usb_hid` |
| Host питание | on / unknown |
| VBUS | yes / unknown |
| Управление | заблокировано, этап обнаружения |

Buttons: **Обновить**, **Выбрать USB HID**, **Выбрать Web Virtual**, **Сбросить счётчик reports**.

**Not present:** газ, руль, ARM, start control, manual control, send to boat.

---

## F. Failure cases

| Symptom | Likely cause |
|---------|----------------|
| `usb_hid` unavailable | Прошит default **`heltec_tx`** (stub) |
| `driver_not_selected` | Выбран **`web_virtual`** |
| `device_not_attached` | TX12 не подключён / нет enumeration |
| `USBH: NO` on OLED | Host stack не скомпилирован или не стартовал |
| `USBH: PWR?` | Нет VBUS 5V |
| Нет reports | Неправильный Type-C порт (flash port вместо host) |
| Нет reports | Charge-only кабель |
| Нет reports | TX12 не в HID/joystick mode |
| Нет reports | D+/D- перепутаны или нет GND |
| Нет reports | Insufficient power |
| `control_allowed: true` | **Bug** — must never happen in this phase |

---

## G. Expected behavior (no embedded tests)

| Guard | Expected |
|-------|----------|
| `heltec_tx_usbhid` | exposes `usb_hid` driver, `usb_host_available=true` |
| `heltec_tx` | `usb_hid` unavailable, message to flash `heltec_tx_usbhid` |
| Device attach | `connected=true` when reports flow |
| HID reports | `report_count` increments |
| Detach | `connected=false`, `last_error=device_not_attached` |
| `detection_phase_only` | always `true`, `control_allowed=false` |
| Bind OK + Pult OK | still **no** manual_control / LoRa mc |
| OLED | includes **CTRL:LOCK** |
| API | never `control_allowed=true` |

---

## H. Bind vs USB Host

Bind (TX.CMD.BIND.2) and USB Host are **separate** in UI:

- Bind: SAVED / OK / LOST
- Pult: NO / OK

Even if **Bind OK** and **Pult OK**, `control_allowed` remains **false** on this task.

---

## I. TX12 shows USB mode but Heltec sees no device

**Symptom:** TX12 offers USB connection mode (VBUS likely present), but Heltec `connected=false`, `usb_connect_event_count=0`.

This usually means **power OK, data lines not working**.

Checklist:

1. VBUS is probably present (TX12 USB menu appears).
2. Verify **D+ = GPIO20** (ESP32-S3 USB OTG).
3. Verify **D- = GPIO19**.
4. Verify **common GND** (Heltec ↔ host breakout ↔ TX12).
5. Use **external USB Host breakout**, not onboard Type-C (device/flash port).
6. Check **D+ / D- not swapped**.
7. Use a **data-capable** cable (not charge-only).
8. Keep wires **short** (<15 cm bench).
9. Open `GET /api/usb-host/status`:
   - `events.usb_connect` (usb_connect_event_count)
   - `events.device_connected`
   - `events.hid_reports` (hid_report_callback_count)
   - `diagnosis` (`host_ok_no_device`, `vbus_seen_no_data`, etc.)
10. If **USB events = 0** → problem is almost certainly **hardware data lines** (D+/D-/GND/wiring).
11. If **device events > 0** but **hid_reports = 0** → HID parser or TX12 not in **USB Joystick** mode.

Web UI: **Пульт одиночный** → **USB Host диагностика** block shows diagnosis hints.
