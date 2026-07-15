# TX DIRECT_SINGLE — Pult Connection Detection Audit

Task: **TX.DIRECT_SINGLE.PULT.1**  
Date: 2026-07-11  
Firmware: `0.3.0-heltec`

## Executive summary

| Question | Answer |
|----------|--------|
| Real local pult support in firmware? | **Partial** — drivers exist; Type-C alone does not auto-detect |
| Default build (`heltec_tx`) | USB HID **stub**; active driver **web_virtual** |
| Type-C on Heltec TX | **USB device** (flash/serial), **not USB Host** |
| Why `pult_not_connected` on bench | Expected: no host stack + wrong driver + no fresh input |
| Conclusion code | **C + D + E** (see §9) |

**Acceptance recommendation:** **ACCEPT_WITH_FOLLOWUPS**

---

## 1. Files reviewed

| Area | Files |
|------|-------|
| Pult input layer | `transmitter/include/pult_input_driver.h`, `pult_input_manager.h`, `pult_input_status.h`, `src/pult_input_manager.cpp` |
| USB HID | `usb_hid_pult_input.*`, `usb_hid_backend*.cpp`, `usb_hid_pult_config.h` |
| Mode / control | `transmitter/src/app.cpp`, `common/argo_common/src/operation_mode.cpp`, `protocol_constants.h` |
| API | `transmitter/src/web_server.cpp` — `/api/pult`, `/api/pult/status`, `/api/mode`, `/api/direct-single` |
| UI | `transmitter/data/app.js` |
| OLED | `common/argo_common/src/display_manager.cpp` |
| Build | `transmitter/platformio.ini` — `heltec_tx` (stub), `heltec_tx_usbhid` (real host) |
| Docs | `docs/wiring/tx12_usb_hid.md`, `docs/testing/tx12_usb_hid_backend_matrix.md` |

---

## 2. Pult input architecture

```
Physical inputs (future / optional)
  ├─ USB HID gamepad (TX12)     → UsbHidPultInput → usb_hid backend (espusbhost1 or stub)
  ├─ Web Virtual sliders        → WebVirtualPultInput (mock/bench)
  └─ Serial CRSF/PPM (stub)     → SerialCrsfOrPpmInput (not implemented)

PultInputManager
  ├─ active driver (default: web_virtual)
  ├─ isConnected() = active driver connected
  └─ hasFreshInput() = input within kPultInputTimeoutMs (500 ms)

App (DIRECT_SINGLE)
  ├─ pult_.isConnected() → pult_connected in API/OLED
  ├─ refreshModeBlockReason() → pult_not_connected
  └─ manual_control only if manual_enabled_ (never auto on mode switch)
```

### Drivers

| Driver | Supported (default build) | Connected when |
|--------|-------------------------|----------------|
| `web_virtual` | yes | After `POST /api/pult/virtual-input` or UI slider send; fresh < 500 ms |
| `usb_hid` | **no** (stub) | Never on `heltec_tx`; on `heltec_tx_usbhid` when USB host sees HID reports |
| `serial_crsf_ppm` | no | Never (future) |

There is **no** automatic “Type-C cable plugged → pult_connected” path. Connection is **driver-specific**.

---

## 3. USB Type-C reality (Heltec WiFi LoRa 32 V3)

| Topic | Finding |
|-------|---------|
| USB-C on TX | Typically **USB device** (programming, serial CDC) to PC |
| USB Host for TX12 | Requires **ESP32-S3 USB host mode** + **OTG/host wiring** (D+/D-) + often **VBUS 5V** |
| Direct Type-C TX ↔ TX12 | If **both are USB devices**, link **cannot enumerate** without a host |
| Default firmware | `ENABLE_USB_HID_PULT=0` → stub backend → `usb_host_not_available` |
| Real host firmware | Env `heltec_tx_usbhid`, EspUsbHost 1.0.1, raw HID interrupt IN |
| USB CDC host for pult | **Not implemented** |
| TinyUSB host in default Arduino bundle | Device-side TinyUSB present; **no** full `usb/hid_host.h` for native IDF backend |

See `docs/wiring/tx12_usb_hid.md` — TX12 **PC precheck PASSED** (joy.cpl). Problem is on **Heltec host side**, not EdgeTX.

---

## 4. What sets `pult_connected`

Source: `PultInputManager::isConnected()` → active driver's `isConnected()`.

| Scenario | Active driver | Result |
|----------|---------------|--------|
| Fresh from Web UI | `web_virtual` | `true` briefly after virtual input |
| Default boot, DIRECT_SINGLE, Type-C only | `web_virtual` | `false` (no virtual input) |
| User selects `usb_hid`, default build | selection **fails** (`driver_not_supported`) or stays on web_virtual |
| `heltec_tx_usbhid`, driver `usb_hid`, TX12 on host port | `true` when HID reports received |
| Type-C device port only, no host wiring | always `false` for usb_hid |

**`pult_connected` is not a GPIO/cable-detect flag.**

---

## 5. DIRECT_SINGLE mode logic

On `POST /api/mode {"mode":"DIRECT_SINGLE"}`:

- `manual_enabled_` reset to **false** (`applyDirectSingleSideEffects`)
- `control_owner` = LOCAL_PULT only if `manual_enabled_` (stays NONE until enable)
- Block reasons (priority in `refreshModeBlockReason`):
  1. `no_selected_vehicle`
  2. `selected_vehicle_offline`
  3. `bind_required` (bypassed if `kAllowUnboundDirectSingleMock=true`)
  4. **`pult_not_connected`**

No false “ready” when pult missing — UI/OLED/API show block reason.

### Detection phase guard (this task)

`kPultDetectionPhaseOnly = true` in `hardware_config.h`:

- `kPultControlRuntimeEnabled = false`
- No LoRa `mc` auto-send (`processDirectSingleAutoSend` disabled)
- `enableManualControl` → `control_runtime_disabled`
- API `control_allowed` always **false** in `/api/pult`

---

## 6. API endpoints

| Endpoint | Purpose |
|----------|---------|
| `GET /api/pult` | Compact read-only detection status |
| `GET /api/pult/status` | Full pult + drivers diagnostics |
| `GET /api/direct-single` | Mode + `pult_connected`, `block_reason` |
| `GET /api/mode` | Operation mode, bind, block |

Example `GET /api/pult` (default build, DIRECT_SINGLE, no input):

```json
{
  "connected": false,
  "interface": "mock",
  "active_driver": "web_virtual",
  "last_seen_ms": 0,
  "last_error": "",
  "control_allowed": false,
  "control_runtime_enabled": false,
  "detection_phase_only": true,
  "block_reason": "pult_not_connected",
  "usb_hid_compiled": false,
  "usb_host_enabled": false,
  "build_env": "heltec_tx"
}
```

---

## 7. OLED (DIRECT_SINGLE)

```
A.R.G.O. TX
MODE: SINGLE
Boat: BOAT-001/NONE  B:OK/NO
Pult: OK/NO  IN:mock/usb_hid/none
```

No “ready” without `Pult: OK`.

---

## 8. Runtime guards verified

| Guard | Status |
|-------|--------|
| DIRECT_SINGLE does not auto-enable manual_control | OK — `manual_enabled_` false on mode switch |
| `pult_connected=false` blocks control path | OK — block reason + `directPultControlAllowed()` false |
| bind / vehicle / safe / range_test blocks | OK — existing logic |
| LoRa mc not sent in detection phase | OK — `kPultControlRuntimeEnabled=false` |
| No motor/servo/SpeedyBee | OK — mock only unchanged |

---

## 9. Root cause classification

**Primary:** **C** — Type-C TX is not USB Host; direct cable to TX12 cannot work.

**Also:** **D** — On default `heltec_tx`, USB HID host driver is stub (`usb_host_not_available`).

**Also:** **E** — Even with host firmware, user must select `usb_hid` driver; default is `web_virtual`.

**Not:** **A** (pult layer exists), **B** alone (UART path exists as stub only), **F** (UI/API now expose honest status).

---

## 10. Manual bench checklist

1. TX powered from battery (not only USB serial to PC).
2. Open Web UI (AP: hold button 3 s → `ARGO_TX_XXXX`).
3. Enable **Пульт одиночный** / DIRECT_SINGLE.
4. Connect TX12 to TX via Type-C.
5. Observe:
   - [ ] `Pult: NO` on OLED (expected on default build)
   - [ ] `/api/pult` → `connected: false`, `interface: mock` or `none`
   - [ ] `block_reason: pult_not_connected` or `usb_host_not_available`
   - [ ] `last_seen_ms` does **not** increase from cable alone
6. Connect TX12 to **PC** → `joy.cpl` → **PASSED** (HID joystick).
7. Connect TX to PC → appears as **COM** (USB serial device).
8. Conclusion: both sides are USB **devices**; direct Type-C needs **Heltec as host** + `heltec_tx_usbhid` + OTG wiring.

### To get `pult_connected=true` (follow-up hardware/software)

1. Flash **`heltec_tx_usbhid`** (not default `heltec_tx`).
2. Wire **USB host/OTG** to ESP32-S3 USB pins + VBUS as required.
3. Web UI → select driver **USB HID TX12**.
4. Verify `/api/pult/status`: `report_count` increases, `connected: true`.
5. Tune HID mapping after reports flow.

---

## 11. Tests

No embedded unit test framework in repo. Logic covered by:

- Manual checklist (§10)
- Build verification (§12)
- Documented expectations in this audit

### Expected test matrix (when tests added)

| Case | Expected |
|------|----------|
| DIRECT_SINGLE, no pult | `pult_not_connected` |
| Mode switch | `manual_control_enabled` stays false |
| `pult_connected=false` | `control_allowed=false` |
| bind + boat, no pult | still blocked |
| safe_mode / range_test | blocks control |
| `/api/pult` | reports interface + block_reason |
| OLED DIRECT_SINGLE | Pult OK/NO |

---

## 12. Build verification

```bash
cd transmitter
python -m platformio run -e heltec_tx          # SUCCESS (2026-07-11)
python -m platformio run -e heltec_tx -t buildfs  # SUCCESS (2026-07-11)

cd ../commander
python -m platformio run -e heltec_cmd         # SUCCESS (2026-07-11)
```

---

## 13. Changes in this task (code)

| File | Change |
|------|--------|
| `hardware_config.h` | `kPultDetectionPhaseOnly`, `kPultControlRuntimeEnabled` |
| `pult_input_status.h/cpp` | `PultInputStatus` model |
| `pult_input_manager.*` | `getInputStatus()`, `detectionBlockReason()` |
| `app.cpp` | `GET /api/pult` data, runtime guards, OLED fields |
| `web_server.cpp` | `GET /api/pult` |
| `display_manager.cpp` | DIRECT_SINGLE: Boat/Bind/Pult/IN |
| `app.js` | Detection card, hide control in detection phase |

---

## 14. Safety confirmation

- No manual_control LoRa runtime in detection phase
- No throttle/steering command path enabled
- No motor/servo/failsafe changes
- No unsafe auto-enable of control

---

## 15. Follow-ups

1. Flash `heltec_tx_usbhid` + USB host hardware path.
2. Select `usb_hid` driver in UI.
3. Set `kPultDetectionPhaseOnly = false` when ready for manual control phase.
4. Optional: UART/SBUS/CRSF wired input on dedicated pins (not Type-C).
