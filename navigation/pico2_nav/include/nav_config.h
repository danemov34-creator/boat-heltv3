#pragma once

#ifndef NAV_ID
#define NAV_ID "NAV-001"
#endif

#ifndef NAV_VEHICLE_ID
#define NAV_VEHICLE_ID "BOAT-001"
#endif

#ifndef NAV_PROTOCOL_VERSION
#define NAV_PROTOCOL_VERSION 1
#endif

#ifndef NAV_USB_SERIAL_BAUD
#define NAV_USB_SERIAL_BAUD 115200
#endif

#ifndef NAV_FW_VERSION
#define NAV_FW_VERSION "nav-pico2-v0.2-gps"
#endif

#ifndef NAV_GPS_ENABLED
#define NAV_GPS_ENABLED 1
#endif

#ifndef NAV_GPS_UART_NUM
#define NAV_GPS_UART_NUM 0
#endif

#ifndef NAV_GPS_UART_BAUD
#define NAV_GPS_UART_BAUD 9600
#endif

#ifndef NAV_GPS_UART_TX_PIN
#define NAV_GPS_UART_TX_PIN 0
#endif

#ifndef NAV_GPS_UART_RX_PIN
#define NAV_GPS_UART_RX_PIN 1
#endif

#ifndef NAV_FAKE_SENSORS
#define NAV_FAKE_SENSORS 1
#endif

constexpr const char* kNavBoardName = "pico2";
constexpr const char* kNavSrc = "nav";
constexpr const char* kNavDst = "debug";

constexpr unsigned long kNavHbIntervalMs = 1000;
constexpr unsigned long kNavStatusIntervalMs = 2000;
constexpr unsigned long kNavSensorIntervalMs = 1000;
constexpr unsigned long kNavObstacleIntervalMs = 1000;
constexpr unsigned long kNavGpsStatusIntervalMs = 1000;

constexpr unsigned long kSerialWaitMs = 2000;
constexpr unsigned long kLedNormalHalfPeriodMs = 500;
constexpr unsigned long kLedSlowHalfPeriodMs = 1000;
constexpr unsigned long kLedErrorHalfPeriodMs = 100;
constexpr unsigned long kLedFixPulseHalfPeriodMs = 125;
constexpr unsigned long kLedFixPulseWindowMs = 800;

constexpr unsigned long kGpsNoBytesTimeoutMs = 3000;

constexpr float kBlockDistanceM = 1.0f;
