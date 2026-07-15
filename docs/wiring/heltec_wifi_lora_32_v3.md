# Heltec WiFi LoRa 32 V3 — ARGO wiring

Platform: **Heltec WiFi LoRa 32 V3** (ESP32-S3 + SX1262 + SSD1306)

## LoRa SX1262

| Signal | GPIO |
|--------|------|
| CS | 8 |
| SCK | 9 |
| MOSI | 10 |
| MISO | 11 |
| RST | 12 |
| BUSY | 13 |
| DIO1 | 14 (RX interrupt) |

## OLED SSD1306 I2C

| Signal | GPIO |
|--------|------|
| SDA | 17 |
| SCL | 18 |
| RST | 21 |
| Vext | 36 (active LOW — power for OLED + LoRa RF) |

## Onboard button GPIO0

| Hold | Action |
|------|--------|
| 3 s | Toggle Wi-Fi AP / Web UI |
| 10 s | Safe mode + AP on |

## Reserved (future carrier board)

| Signal | GPIO | Status |
|--------|------|--------|
| External button | 2 | disabled (`kUseExternalServiceButton=false`) |
| External LED system | 47 | disabled |
| External LED link | 48 | disabled |

## LoRa RF settings (both roles must match)

| Parameter | Value |
|-----------|-------|
| Frequency | 868.0 MHz (EU868) |
| Bandwidth | 125 kHz |
| Spreading factor | 7 |
| Coding rate | 5 |
| Sync word | 0x12 |
| TX power | 14 dBm |
| Preamble | 8 |
| CRC | enabled |

## Payload limit

Max JSON line: **220 bytes** (warn at 180). See `/api/protocol`.

## Not connected (v0.3)

- Motor / ESC
- Servo
- SpeedyBee

All motion is **mock only** via Web UI and LoRa `mc` messages.
