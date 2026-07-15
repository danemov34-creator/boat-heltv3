# TX USB Host — Hardware Path Audit (TX12 / Heltec TX)

Task: **TX.USBHOST.1**  
Date: 2026-07-11  
Board: **Heltec WiFi LoRa 32 V3** (ESP32-S3 + SX1262 + SSD1306)

Related: [tx12_usb_hid.md](../wiring/tx12_usb_hid.md), [heltec_wifi_lora_32_v3.md](../wiring/heltec_wifi_lora_32_v3.md)

---

## 1. MCU and native USB

| Item | Finding |
|------|---------|
| MCU | **ESP32-S3** (dual-core, Wi-Fi/BT, native USB OTG) |
| Native USB pins | **USB D+**, **USB D-** on ESP32-S3 (internal USB PHY) |
| USB Serial/JTAG | Separate built-in path used for **programming and serial monitor** |
| Host stack (firmware) | `heltec_tx_usbhid` → EspUsbHost **1.0.1** on ESP32-S3 USB Host API |

---

## 2. Onboard Type-C connector (Heltec V3)

| Question | Answer |
|----------|--------|
| Is onboard Type-C native USB OTG for host? | **No** — wired as **USB device** (USB-Serial/JTAG + flashing) |
| Used for | Firmware upload, `monitor`, Web UI development on PC |
| Can it host TX12 directly? | **No** — PC/Heltec both act as device; no VBUS host role |
| Conflict with flashing? | Programming port must stay **device**; do not rewire for host while using as primary flash port |

**Conclusion:** The factory Type-C on Heltec TX **cannot** physically serve as USB Host for TX12 without a separate host wiring path.

---

## 3. Recommended USB Host hardware path

For bench / carrier board:

| Signal | Path |
|--------|------|
| D+ / D- | ESP32-S3 native USB OTG data lines (not the programming-only bridge) |
| GND | Common ground Heltec ↔ TX12 ↔ bench supply |
| VBUS 5V | **Host must supply 5V** to TX12 device port (external switch / PMIC / boost) |
| CC / ID | Proper **USB OTG** or **Type-A host socket** wiring; ID pin or CC pull-downs per OTG spec |
| Connector | Prefer **USB-A female host port** or **micro-USB OTG** breakout wired to S3 USB pins |

Firmware env: **`heltec_tx_usbhid`** (not default `heltec_tx`).

---

## 4. VBUS 5V on TX12

| Topic | Detail |
|-------|--------|
| Who supplies VBUS | **Heltec TX (host)** must assert ~5V on VBUS when acting as host |
| Onboard Heltec Type-C | Does **not** provide host VBUS to external devices |
| TX12 power | May also need its own battery; USB HID mode still expects device-side VBUS for enumeration |
| Current | Budget **≥500 mA** transient for gamepad enumeration; measure on bench |
| Firmware sense | No dedicated VBUS sense GPIO in v0.3 — software reports `vbus_known=false` until device enumerates; heuristic `on` when HID connected |

---

## 5. Power limits and risks

| Risk | Mitigation |
|------|------------|
| Reverse power into PC | Never tie host VBUS to PC Type-C flash port |
| Back-powering Heltec from TX12 | Use host power switch; common GND only after verifying polarity |
| Polarity / D+/D- swap | Use labeled breakout; verify with USB meter or scope |
| Charge-only cable | No data — use **data-capable** USB cable |
| Insufficient 5V | Power Heltec from battery/bench supply; do not rely on PC USB for host loads |
| Shared GND missing | TX12 will not enumerate — verify GND continuity |

---

## 6. Port summary

| Port / path | Role | Use for TX12 |
|-------------|------|--------------|
| Heltec onboard Type-C | USB **device** (COM, flash) | **No** — diagnostics only |
| ESP32-S3 USB OTG (external wiring) | USB **host** (with VBUS) | **Yes** — TX12 HID |
| Web Virtual | Software mock input | Bench fallback, no hardware |

---

## 7. Bench wiring checklist

- [ ] Heltec powered from **battery or bench supply** (not only PC serial USB)
- [ ] **Separate** USB host connector wired to ESP32-S3 D+/D- (not flash Type-C)
- [ ] **5V VBUS** enabled on host port when stack starts (hardware switch)
- [ ] **Common GND** Heltec ↔ host connector ↔ TX12
- [ ] **Data-capable** cable / OTG adapter (not charge-only)
- [ ] TX12 in **USB Joystick** mode (verified on PC via `joy.cpl` first)
- [ ] Flash **`heltec_tx_usbhid`** + LittleFS
- [ ] Web UI → driver **`usb_hid`**
- [ ] `GET /api/pult/status` → `report_count` increases when moving sticks
- [ ] OLED DIRECT_SINGLE: `IN:USB HID`, `Pult:OK`, `Rpt:N`, `CTRL:LOCK`

---

## 8. Software guards (this task)

- `kPultDetectionPhaseOnly = true`
- `control_allowed = false` always in API
- No manual_control / LoRa mc / throttle / steering runtime
- Bind persistence (TX.CMD.BIND.2) is **independent** of USB Host detection

---

## 9. Acceptance note

Firmware default path: **`heltec_tx`** + **`heltec_cmd`**. Pult/USB Host **frozen**.

Real TX12 USB HID remains **experimental** (`heltec_tx_usbhid`) — requires **external USB Host wiring + VBUS** — the onboard Type-C alone is **insufficient**.

---

## 10. ESP32-S3 USB OTG pin reference (Heltec V3)

| Signal | GPIO |
|--------|------|
| USB D+ | **GPIO20** |
| USB D- | **GPIO19** |
| GND | Common with TX12 |

Use these pins on an **external host connector**, not the factory Type-C device port.

---

## 11. Deep diagnostics API (TX.USBHOST.3)

- `GET /api/usb-host/status` — enumeration counters, diagnosis, events
- `POST /api/usb-host/reset-stats` — reset event/report counters
- `/api/pult/status` → `drivers[]` usb_hid entry includes `diagnosis`, `usb_connect_event_count`, etc.

Diagnosis values: `stub_build`, `host_not_enabled`, `host_ok_no_device`, `vbus_seen_no_data`, `device_seen_no_hid`, `hid_seen_no_reports`, `reports_ok`, `backend_error`.
