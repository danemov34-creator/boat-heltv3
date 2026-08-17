# VESC Gateway → Heltec Commander (telemetry UART)

## Roles

| Node | Role |
|------|------|
| **VESC Gateway** (ESP / bridge) | Polls VESC; emits JSON Lines telemetry / status / hello / config session. |
| **Heltec Commander** | RX-only ingest; Web UI + compact LoRa `vt` toward TX→ARGO. |

**Out of scope:** motor duty/current/RPM commands, VESC Tool passthrough from Commander, throttle.

## Wiring (Heltec WiFi LoRa 32 V3)

| VESC Gateway | Heltec CMD |
|--------------|------------|
| TX | **GPIO39** (VESC RX) |
| GND | GND |

Optional (unused by Commander TX path; RX-only is OK):

| VESC Gateway | Heltec CMD |
|--------------|------------|
| RX | **GPIO40** (VESC TX, optional) |

**Baud:** 115200

### Do **not** use on Heltec for VESC

| Pin | Reason |
|-----|--------|
| GPIO33 / GPIO34 | **NavBus** |
| GPIO19 / GPIO20 | FC MAVLink |
| GPIO17 / GPIO18 | OLED I2C |
| LoRa pins | Radio |

## UART note

Heltec FC already uses **UART1**. `heltec_cmd` enables VESC on **UART2** (`-DARGO_VESC_UART_NUM=2`) and disables the GPS UART that would otherwise share UART2. FC GPS via MAVLink remains available.

## WROOM Commander

Override pins via platformio `-D` flags, typically:

```
-DARGO_VESC_UART_RX_PIN=32
-DARGO_VESC_UART_TX_PIN=33
```

Do not reuse NavBus 33/34 on Heltec builds.

## API / UI

- `GET /api/vesc/status`
- `POST /api/vesc/reset-stats` (counters only)
- Web UI tab **VESC Gateway** (read-only; refresh / clear counters only)

## Protocol

See [vesc_telemetry_uart.md](../protocols/vesc_telemetry_uart.md).
