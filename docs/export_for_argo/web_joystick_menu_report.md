# Web Joystick Menu Report (M18) — boat-heltec → А.Р.Г.О

**Marker:** `READY_FOR_ARGO_WEB_JOYSTICK_MENU_REVIEW`  
**Date:** 2026-07-15  
**Mode:** `preview_only`  
**Lock:** `CONTROL_DISABLED_M18`  
**control_enabled:** always `false`

> Joystick preview only. No motor / servo / throttle / steering / arm / disarm / manual_control outbound from this menu.

## 1. Where is the web page

| Role | Path on device | Static assets |
|------|----------------|---------------|
| Transmitter (TX) | SPA tabs + `/argo/joystick`, `/argo/test-polygon` | `transmitter/data/` |
| Commander (CMD) | SPA tabs + `/argo/joystick`, `/argo/test-polygon` | `commander/data/` |

Page logic: `joystick_preview.js` (Browser **Gamepad API**). ESP32 does **not** read Xbox HID for this feature.

## 2. Menu items

- **А.Р.Г.О** — brand header (existing)
- **Тестовый полигон** — tab `polygon` → contract path `/argo/test-polygon`
- **Джойстик** — tab `joystick` → contract path `/argo/joystick` (title: Джойстик / Xbox Preview)

## 3. Endpoints

**Allowed**

| Method | Path | Notes |
|--------|------|-------|
| GET | `/argo/joystick` | serves `index.html`, opens joystick tab |
| GET | `/argo/test-polygon` | serves `index.html`, opens polygon tab |
| GET | `/api/argo/joystick-mapping` | current preview mapping |
| POST | `/api/argo/joystick-mapping` | save preview mapping only |
| GET | `/api/argo/status` | `mapping_loaded`, `control_enabled:false`, `safety_lock` |

**Rejected (403 + `JoystickControlBlockedM18`)**

- POST `/api/control`, `/api/throttle`, `/api/steering`, `/api/arm`, `/api/disarm`, `/api/servo`, `/api/motor`, `/api/raw-send`
- POST `/api/manual-control` (CMD stub)
- TX: POST `/api/manual-control/enable|send|stop` → **403 CONTROL_DISABLED_M18** (disabled for M18)

**Not used by joystick:** CMD `/api/bench/*` remains local dry-bench with explicit confirms; joystick UI never calls them.

## 4. Mapping storage

- File: LittleFS `/argo_joystick_mapping.json`
- Fallback: RAM-only if FS write fails (`storage: "ram"` in response)
- POST forces `mode=preview_only`, `control_enabled=false`, `safety_lock=CONTROL_DISABLED_M18`
- Rejects `control_enabled:true`, `mode != preview_only`, and top-level command fields (`throttle`, `steering`, `motor`, `servo`, `arm`, `disarm`, `command`, …)

## 5–7. Manual Xbox checks

| Check | Result |
|-------|--------|
| Xbox USB | **not verified in this Cursor session** (needs operator browser + pad) |
| Xbox Bluetooth | **not verified in this Cursor session** |
| Axes/buttons visible | **code ready: yes** (Gamepad API + UI); hardware verify pending |

## 8. `control_enabled=false` enforced

**yes** — store + API + UI banner; enable attempts return 403 `JoystickControlBlockedM18`.

## 9. Unsafe endpoints

**yes (blocked or unused for joystick)**

- Forbidden control POSTs registered as 403 on TX and CMD
- TX legacy `manual-control/send|enable|stop` hard-blocked for M18
- Joystick preview does not call LoRa/FC/NSU control paths

## 10. Build result

| Env | Command | Result |
|-----|---------|--------|
| TX | `python -m platformio run -e heltec_tx` (cwd `transmitter`) | **SUCCESS** |
| CMD | `python -m platformio run -e heltec_cmd` (cwd `commander`) | **SUCCESS** |
| FS TX | `python -m platformio run -e heltec_tx -t buildfs` (cwd `transmitter`) | **SUCCESS** |
| FS CMD | `python -m platformio run -e heltec_cmd -t buildfs` (cwd `commander`) | **SUCCESS** |

Web assets are LittleFS (`board_build.filesystem = littlefs`); no separate npm build.

## Safety confirmation

- joystick preview only
- no motor / servo / throttle / steering command from joystick page
- no arm / disarm outbound
- no manual_control / rc_override / raw send from joystick
- no bind_req / range_test / mission / swarm from joystick
- `CONTROL_DISABLED_M18` enforced

## Export artifacts

- `docs/export_for_argo/web_joystick_menu_report.md` (this file)
- `docs/export_for_argo/web_joystick_mapping_schema.json`
- `docs/export_for_argo/samples/web_joystick_mapping.preview.json`
- `docs/export_for_argo/samples/web_joystick_preview_state.sample.json`

## Firmware modules

- `argo_joystick_store.{h,cpp}` in both `transmitter/` and `commander/`
- Routes in `web_server.cpp` → `registerArgoJoystickRoutes()`

READY_FOR_ARGO_WEB_JOYSTICK_MENU_REVIEW
