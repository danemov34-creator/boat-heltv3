# Export: Commander ARDU tab (Mission Planner–like) for А.Р.Г.О / NSU

**Date:** 2026-07-16  
**Repo source:** `boat-heltec/commander`  
**Device role:** Heltec Commander (`heltec_cmd`), MAVLink2 UART ↔ ArduPilot FC  
**Audience:** Cursor / integrators working on **НСУ АРГО** (reuse API contract + UI patterns)

---

## 1. What this package is

On-board **web UI + REST API** on the Commander so an operator can configure ArduPilot **without a PC / Mission Planner**, via:

- Wi‑Fi phone → Commander AP → MAVLink → FC  
- (future) same REST contract can be mirrored / proxied by **ARGO NSU**

### ARDU sub-tabs (UI)

| Sub-tab | Mission Planner analogue | Behaviour |
|---------|--------------------------|-----------|
| **Radio Calibration** | SETUP → Radio Calibration | Live RC bars (Roll/Pitch/Throttle/Yaw + Radio 5–16), Reverse, Calibrate → write `RC*_MIN/MAX/TRIM` |
| **Servo Output** | SETUP → Servo Output | Table `# / Position / Reverse / Function / Min / Trim / Max`, writes `SERVOn_*` |
| **Frame Class** | SETUP → Frame Type (Rover) | Cards for `FRAME_CLASS` / `FRAME_TYPE` |
| **Parameters** | CONFIG → Full Parameter List (filtered) | Tree `+ / −` groups: ARMING, FRAME, RC1–16, RCMAP, RC, SERIAL0–6, SERVO1–16 |

### Parameter scope stored on Commander

Only these prefixes are kept from `PARAM_REQUEST_LIST` (RAM-limited):

`ARMING*`, `FRAME*`, `RC*` / `RC1`…`RC16*`, `RCMAP*`, `SERIAL*`, `SERVO*`

---

## 2. REST API (Commander Web AP) — **contract for ARGO**

Base URL (AP): `http://192.168.4.1` (typical Heltec softAP).

All JSON. Errors: `{ "ok": false, "reason": "..." }`.

### Status / live telemetry

| Method | Path | Description |
|--------|------|-------------|
| `GET` | `/api/ardu/status` | FC connected, param fetch progress, live `rc[18]`, `servo[16]`, ages |
| `POST` | `/api/ardu/streams/start` | Request RC_CHANNELS + SERVO_OUTPUT_RAW streams on FC |

### Parameters

| Method | Path | Body | Description |
|--------|------|------|-------------|
| `GET` | `/api/ardu/params?group=all\|ARMING\|FRAME\|RC\|RCMAP\|SERIAL\|SERVO` | — | Filtered cached params |
| `POST` | `/api/ardu/params/fetch` | `{}` | Start full `PARAM_REQUEST_LIST` (filter on RX) |
| `POST` | `/api/ardu/params/read` | `{ "id": "FRAME_CLASS" }` | `PARAM_REQUEST_READ` by name |
| `POST` | `/api/ardu/params/set` | `{ "id", "value", "type"? }` | `PARAM_SET` (only scoped ids) |
| `POST` | `/api/ardu/params/save` | `{ "confirm": "SAVE_PARAMS" }` | `MAV_CMD_PREFLIGHT_STORAGE` (write EEPROM) |

### Radio calibration

| Method | Path | Body |
|--------|------|------|
| `POST` | `/api/ardu/radio/apply` | `{ "channels": [ { "ch":1, "min":1000, "max":2000, "trim":1500 }, ... ] }` |

Writes `RCn_MIN/MAX/TRIM` for each channel.

### Servo output move (optional / safety)

| Method | Path | Body |
|--------|------|------|
| `POST` | `/api/ardu/servo/set` | `{ "servo":1, "pwm":1500, "confirm":"SERVO_OUTPUT_MOVE" }` |

`MAV_CMD_DO_SET_SERVO` (bench-style). Prefer param Set for Function/Min/Trim/Max.

### Example: set boat frame

```http
POST /api/ardu/params/read
{ "id": "FRAME_CLASS" }

POST /api/ardu/params/set
{ "id": "FRAME_CLASS", "value": 2, "type": 9 }

POST /api/ardu/params/save
{ "confirm": "SAVE_PARAMS" }
```

`FRAME_CLASS`: `0` Undefined, `1` Rover, `2` **Boat**, `3` BalanceBot  
`FRAME_TYPE`: `0` Undefined, `1` Omni3, `2` OmniX, `3` OmniPlus

---

## 3. Suggested NSU / ARGO integration

NSU does **not** need to speak MAVLink to the FC. Options:

1. **Proxy REST** — when operator is on ARGO UI, NSU forwards HTTP to Commander (USB gateway already talks to TX; CMD is on the boat — typically via LoRa command or future `ardu_*` JSON lines).  
2. **JSON-Lines commands** (recommended next step for fleet) — mirror the REST verbs:

```text
t=ardu_status_req | ardu_params_get | ardu_param_set | ardu_param_save | ardu_radio_apply | ardu_streams_start
```

Payload shapes can match the REST bodies above; ack with `ok` + same fields as `/api/ardu/*`.

3. **UI reuse** — copy `ardu_ui.js` + ARDU CSS blocks into ARGO web; point `fetch` base URL to Commander when in local AP mode, or to NSU proxy when remote.

Safety: do **not** auto-save EEPROM from NSU without operator confirm (`SAVE_PARAMS`).

---

## 4. Files in this zip

```text
README.md                          ← this file
api/ardu_api_contract.json         ← machine-readable endpoints
samples/ardu_status.sample.json
samples/ardu_params.sample.json
samples/ardu_frame_set.sample.json
ui/ardu_ui.js                      ← ARDU SPA module
ui/ardu_css_fragment.css           ← styles used by ARDU
ui/index.html.snippet.md           ← how tab is wired
firmware/
  fc_mavlink_link.h
  fc_mavlink_link.cpp              ← PARAM / RC / SERVO MAVLink
  app_ardu_methods.cpp.excerpt.md  ← App wrappers + radio apply
  web_server_ardu_routes.cpp.excerpt.md
```

---

## 5. Build / flash hint (Commander)

```bat
cd commander
pio run -e heltec_cmd -t upload --upload-port COMx
pio run -e heltec_cmd -t uploadfs --upload-port COMx
```

`uploadfs` required after UI changes (`ardu_ui.js`, `style.css`, `index.html`).

---

## 6. Out of scope (intentionally)

- Full parameter metadata (units, desc, defaults from XML) — MP has XML; we show id/value only  
- Copter-only frame icons — Rover/Boat cards only  
- Mission upload / guided / arm from ARDU tab  
- Direct NSU USB message types (TX gateway) — stub for ARGO to add
