#pragma once

#include <Arduino.h>

struct ImuStatus {
  bool present = false;
  bool ok = false;
  bool accel_ok = false;
  bool gyro_ok = false;
  bool mag_ok = false;
  uint8_t accel_addr = 0;
  uint8_t gyro_addr = 0;
  char accel_addr_str[8] = "";
  char gyro_addr_str[8] = "";
  float ax = 0.0f;
  float ay = 0.0f;
  float az = 0.0f;
  float gx = 0.0f;
  float gy = 0.0f;
  float gz = 0.0f;
  float roll_deg = 0.0f;
  float pitch_deg = 0.0f;
  float yaw_deg = 0.0f;
  uint32_t samples = 0;
  uint32_t read_errors = 0;
  unsigned long age_ms = 0;
  unsigned long last_read_ms = 0;
  char status[24] = "not_detected";
};
