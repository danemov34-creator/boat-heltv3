#pragma once

#ifndef ARGO_PICO2_SENSOR_ENABLED
#define ARGO_PICO2_SENSOR_ENABLED 1
#endif

#ifndef ARGO_PICO2_UART_NUM
#define ARGO_PICO2_UART_NUM 0
#endif

#ifndef ARGO_PICO2_UART_BAUD
#define ARGO_PICO2_UART_BAUD 115200
#endif

#ifndef ARGO_PICO2_UART_RX_PIN
#define ARGO_PICO2_UART_RX_PIN 15
#endif

#ifndef ARGO_PICO2_UART_TX_PIN
#define ARGO_PICO2_UART_TX_PIN 16
#endif

constexpr bool kPico2SensorEnabled = ARGO_PICO2_SENSOR_ENABLED != 0;
constexpr int kPico2UartNum = ARGO_PICO2_UART_NUM;
constexpr uint32_t kPico2UartBaud = ARGO_PICO2_UART_BAUD;
constexpr int kPico2UartRxPin = ARGO_PICO2_UART_RX_PIN;
constexpr int kPico2UartTxPin = ARGO_PICO2_UART_TX_PIN;
constexpr unsigned long kPico2NotSeenTimeoutMs = 5000;
