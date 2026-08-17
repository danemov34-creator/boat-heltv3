#pragma once

// VESC telemetry/config UART bridge (Commander ← VESC Gateway).
// SAFETY: RX telemetry/status only. No motor commands, no COMM_SET_*, no throttle.
//
// Heltec WiFi LoRa 32 V3 defaults: RX=39, TX=40 (optional; RX-only is OK).
// Do NOT reuse NavBus pins 33/34 on Heltec for VESC.
//
// UART allocation on Heltec:
//   UART0 = NavBus, UART1 = FC MAVLink — VESC must use UART2 via platformio
//   (-DARGO_VESC_UART_NUM=2) and typically disable GPS UART on the same port.
//
// WROOM Commander builds override pins via platformio -D flags, typically:
//   -DARGO_VESC_UART_RX_PIN=32 -DARGO_VESC_UART_TX_PIN=33

#ifndef ARGO_VESC_ENABLED
#define ARGO_VESC_ENABLED 1
#endif
#ifndef ARGO_VESC_UART_NUM
#define ARGO_VESC_UART_NUM 1
#endif
#ifndef ARGO_VESC_UART_BAUD
#define ARGO_VESC_UART_BAUD 115200
#endif
#ifndef ARGO_VESC_UART_RX_PIN
#define ARGO_VESC_UART_RX_PIN 39  // Heltec default
#endif
#ifndef ARGO_VESC_UART_TX_PIN
#define ARGO_VESC_UART_TX_PIN 40  // Heltec; optional TX (RX-only OK)
#endif

constexpr bool kVescEnabled = ARGO_VESC_ENABLED != 0;
constexpr int kVescUartNum = ARGO_VESC_UART_NUM;
constexpr uint32_t kVescUartBaud = ARGO_VESC_UART_BAUD;
constexpr int kVescUartRxPin = ARGO_VESC_UART_RX_PIN;
constexpr int kVescUartTxPin = ARGO_VESC_UART_TX_PIN;
/** Telemetry considered fresh if last sample within this window. */
constexpr unsigned long kVescTelemetryTimeoutMs = 3000;
constexpr unsigned long kVescTelemetryFreshMs = kVescTelemetryTimeoutMs;
/** Gateway considered present if hello within this window. */
constexpr unsigned long kVescHelloTimeoutMs = 5000;
