#pragma once

#ifndef ARGO_GPS_UART_ENABLED
#define ARGO_GPS_UART_ENABLED 1
#endif

#ifndef ARGO_GPS_UART_NUM
#define ARGO_GPS_UART_NUM 2
#endif

#ifndef ARGO_GPS_UART_BAUD
#define ARGO_GPS_UART_BAUD 9600
#endif

#ifndef ARGO_GPS_UART_RX_PIN
#define ARGO_GPS_UART_RX_PIN 4
#endif

#ifndef ARGO_GPS_UART_TX_PIN
#define ARGO_GPS_UART_TX_PIN 5
#endif

constexpr bool kGpsUartEnabled = ARGO_GPS_UART_ENABLED != 0;
constexpr int kGpsUartNum = ARGO_GPS_UART_NUM;
constexpr uint32_t kGpsUartBaud = ARGO_GPS_UART_BAUD;
constexpr int kGpsUartRxPin = ARGO_GPS_UART_RX_PIN;
constexpr int kGpsUartTxPin = ARGO_GPS_UART_TX_PIN;
constexpr unsigned long kGpsNoBytesTimeoutMs = 3000;
