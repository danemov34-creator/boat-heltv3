#pragma once

#ifndef ESP32_NODE_ID
#define ESP32_NODE_ID "ESP32-NAV-001"
#endif

#ifndef ESP32_FW_VERSION
#define ESP32_FW_VERSION "esp32-nav-v0.3-depth"
#endif

#ifndef ESP32_I2C_SDA_PIN
#define ESP32_I2C_SDA_PIN 21
#endif

#ifndef ESP32_I2C_SCL_PIN
#define ESP32_I2C_SCL_PIN 22
#endif

#ifndef ESP32_I2C_FREQ_HZ
#define ESP32_I2C_FREQ_HZ 100000
#endif

#ifndef ESP32_GPS_ENABLED
#define ESP32_GPS_ENABLED 1
#endif

#ifndef ESP32_GPS_RX_PIN
#define ESP32_GPS_RX_PIN 16
#endif

#ifndef ESP32_GPS_TX_PIN
#define ESP32_GPS_TX_PIN 17
#endif

#ifndef ESP32_GPS_BAUD
#define ESP32_GPS_BAUD 9600
#endif

#ifndef ESP32_LED_IMU_PIN
#define ESP32_LED_IMU_PIN 2
#endif

#ifndef ESP32_LED_GPS_PIN
#define ESP32_LED_GPS_PIN 4
#endif

#ifndef ESP32_SENSOR_STATUS_INTERVAL_MS
#define ESP32_SENSOR_STATUS_INTERVAL_MS 1000
#endif

#ifndef ESP32_GPS_STATUS_INTERVAL_MS
#define ESP32_GPS_STATUS_INTERVAL_MS 1000
#endif

#ifndef ESP32_MAG_RAW_INTERVAL_MS
#define ESP32_MAG_RAW_INTERVAL_MS 250
#endif

#ifndef ESP32_DEPTH_ENABLED
#define ESP32_DEPTH_ENABLED 1
#endif

#ifndef ESP32_DEPTH_TRIG_PIN
#define ESP32_DEPTH_TRIG_PIN 18
#endif

#ifndef ESP32_DEPTH_ECHO_PIN
#define ESP32_DEPTH_ECHO_PIN 19
#endif

#ifndef ESP32_DEPTH_STATUS_INTERVAL_MS
#define ESP32_DEPTH_STATUS_INTERVAL_MS 500
#endif

// Kept for older build_flags / status JSON
#ifndef ESP32_DEPTH_RX_PIN
#define ESP32_DEPTH_RX_PIN ESP32_DEPTH_ECHO_PIN
#endif
#ifndef ESP32_DEPTH_TX_PIN
#define ESP32_DEPTH_TX_PIN ESP32_DEPTH_TRIG_PIN
#endif
#ifndef ESP32_DEPTH_UART_BAUD
#define ESP32_DEPTH_UART_BAUD 9600
#endif

constexpr const char* kEsp32Src = "esp32";
constexpr const char* kEsp32I2cBusName = "i2c0";

constexpr unsigned long kSerialWaitMs = 2000;
constexpr unsigned long kMagStaleTimeoutMs = 2000;
constexpr unsigned long kGpsNoBytesTimeoutMs = 3000;

constexpr unsigned long kLedImuOkHalfMs = 500;
constexpr unsigned long kLedImuFailHalfMs = 1000;
constexpr unsigned long kLedImuErrorHalfMs = 150;
constexpr unsigned long kLedGpsBytesHalfMs = 500;
constexpr unsigned long kLedGpsNoBytesHalfMs = 1000;
constexpr unsigned long kLedGpsFixPulseHalfMs = 125;
constexpr unsigned long kLedGpsFixPulseWindowMs = 800;

constexpr float kMagSaturationUt = 1200.0f;
