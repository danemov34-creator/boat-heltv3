#pragma once

#ifndef ARGO_NAVBUS_ENABLED
#define ARGO_NAVBUS_ENABLED 1
#endif

#ifndef ARGO_NAVBUS_UART_NUM
#define ARGO_NAVBUS_UART_NUM 0
#endif

#ifndef ARGO_NAVBUS_UART_BAUD
#define ARGO_NAVBUS_UART_BAUD 115200
#endif

#ifndef ARGO_NAVBUS_UART_RX_PIN
#define ARGO_NAVBUS_UART_RX_PIN 33
#endif

#ifndef ARGO_NAVBUS_UART_TX_PIN
#define ARGO_NAVBUS_UART_TX_PIN 34
#endif

constexpr bool kNavBusEnabled = ARGO_NAVBUS_ENABLED != 0;
constexpr int kNavBusUartNum = ARGO_NAVBUS_UART_NUM;
constexpr uint32_t kNavBusUartBaud = ARGO_NAVBUS_UART_BAUD;
constexpr int kNavBusUartRxPin = ARGO_NAVBUS_UART_RX_PIN;
constexpr int kNavBusUartTxPin = ARGO_NAVBUS_UART_TX_PIN;
constexpr unsigned long kNavBusHbTimeoutMs = 3000;
