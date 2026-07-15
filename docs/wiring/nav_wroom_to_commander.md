# NAV ESP32 WROOM → Heltec Commander (NavBus)

## Roles

| Node | Role |
|------|------|
| **ESP32 WROOM NAV** | Sensors + telemetry only (GPS, IMU). **Does not** control motor or rudder. |
| **Heltec Commander** | Receives NavBus JSON Lines; optional local **Bench Test** actuators via MAVLink to ArduPilot. |

Out of scope for this link: LoRa `manual_control`, NSU actuator control, TX12/pult, autonomy.

## Wiring (minimal read-only)

| WROOM NAV | Heltec CMD |
|-----------|------------|
| TX (GPIO25) | GPIO33 / NavBus RX |
| GND | GND |

Optional full duplex:

| WROOM NAV | Heltec CMD |
|-----------|------------|
| RX (GPIO26) | GPIO34 / NavBus TX |

**Baud:** 115200

## Pins not to use on Heltec CMD

| Pin | Reason |
|-----|--------|
| GPIO19 / GPIO20 | FC MAVLink UART |
| GPIO17 / GPIO18 | OLED I2C |
| GPIO43 / GPIO44 | USB Serial / CP2102 |
| GPIO0 | Button |
| GPIO36 | Vext |
| LoRa pins | Radio |

## Pins on WROOM

| Function | Pins |
|----------|------|
| GPS NEO-M8N | UART2 GPIO16 RX / GPIO17 TX |
| Troyka I2C | GPIO21 SDA / GPIO22 SCL |
| **NavBus** | UART1 **TX=25**, **RX=26** |

Do **not** share the GPS UART with NavBus.

## Protocol

See [navbus_wroom.md](../protocols/navbus_wroom.md).

## API / UI

- `GET /api/nav/status`
- Web UI tab **Навигация**
- Compact LoRa heartbeat field `n` (NAV summary)
