#pragma once

// Commander ↔ Flight Controller UART / MAVLink2 (read-only)
// Override via platformio.ini build_flags.

#ifndef ARGO_FC_MAVLINK_ENABLED
#define ARGO_FC_MAVLINK_ENABLED 1
#endif

#ifndef ARGO_FC_UART_NUM
#define ARGO_FC_UART_NUM 1
#endif

#ifndef ARGO_FC_UART_BAUD
#define ARGO_FC_UART_BAUD 57600
#endif

#ifndef ARGO_FC_UART_TX_PIN
// GPIO20 = ESP32-S3 USB D+; OK for FC UART while TX12 USB Host is frozen on Commander.
#define ARGO_FC_UART_TX_PIN 20
#endif

#ifndef ARGO_FC_UART_RX_PIN
// GPIO19 = ESP32-S3 USB D-; do not use GPIO17/18 (OLED I2C).
#define ARGO_FC_UART_RX_PIN 19
#endif

constexpr unsigned long kFcHeartbeatTimeoutMs = 3000;

#if ARGO_FC_MAVLINK_ENABLED
constexpr bool kFcMavlinkEnabled = true;
#else
constexpr bool kFcMavlinkEnabled = false;
#endif

constexpr int kFcUartNum = ARGO_FC_UART_NUM;
constexpr uint32_t kFcUartBaud = ARGO_FC_UART_BAUD;
constexpr int kFcUartTxPin = ARGO_FC_UART_TX_PIN;
constexpr int kFcUartRxPin = ARGO_FC_UART_RX_PIN;
