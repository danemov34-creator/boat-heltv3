#pragma once

#ifndef PICO2_NODE_ID
#define PICO2_NODE_ID "PICO2-SENSOR-001"
#endif

#ifndef PICO2_FW_VERSION
#define PICO2_FW_VERSION "pico2-sensor-v0.4-troyka"
#endif

#ifndef ENABLE_TROYKA_IMU_MAG
#define ENABLE_TROYKA_IMU_MAG 1
#endif

#ifndef PICO2_I2C_SDA_PIN
#define PICO2_I2C_SDA_PIN 4
#endif

#ifndef PICO2_I2C_SCL_PIN
#define PICO2_I2C_SCL_PIN 5
#endif

#ifndef PICO2_I2C_FREQ_HZ
#define PICO2_I2C_FREQ_HZ 100000
#endif

#ifndef PICO2_CMD_UART_TX_PIN
#define PICO2_CMD_UART_TX_PIN 8
#endif

#ifndef PICO2_CMD_UART_RX_PIN
#define PICO2_CMD_UART_RX_PIN 9
#endif

#ifndef PICO2_CMD_UART_BAUD
#define PICO2_CMD_UART_BAUD 115200
#endif

#ifndef PICO2_SENSOR_STATUS_INTERVAL_MS
#define PICO2_SENSOR_STATUS_INTERVAL_MS 1000
#endif

#ifndef PICO2_MAG_RAW_INTERVAL_MS
#define PICO2_MAG_RAW_INTERVAL_MS 250
#endif

constexpr const char* kPico2Src = "pico2";
constexpr const char* kPico2DstCmd = "cmd";
constexpr const char* kPico2I2cBusName = "i2c0";

constexpr unsigned long kSerialWaitMs = 2000;
constexpr unsigned long kMagStaleTimeoutMs = 2000;
constexpr unsigned long kLedHalfPeriodMs = 500;

constexpr float kMagSaturationUt = 1200.0f;
