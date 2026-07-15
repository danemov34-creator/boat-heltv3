#pragma once

#include <Arduino.h>

struct SensorStats {
  unsigned long boot_ms = 0;
  uint32_t tx_count = 0;
  uint32_t rx_lines = 0;
  uint32_t parse_errors = 0;
  char last_command[24] = "";
};

struct MagnetometerStatus {
  bool present = false;
  bool ok = false;
  uint8_t address = 0;
  char address_str[8] = "";
  char bus[8] = "i2c0";
  uint32_t samples = 0;
  uint32_t read_errors = 0;
  uint32_t config_errors = 0;
  unsigned long age_ms = 0;
  unsigned long last_read_ms = 0;
  float x_uT = 0.0f;
  float y_uT = 0.0f;
  float z_uT = 0.0f;
  float magnitude_uT = 0.0f;
  float temperature_c = 0.0f;
  bool saturated = false;
  bool calibrated = false;
  char calibration_state[24] = "uncalibrated";
  char status[20] = "not_detected";
  bool has_reading = false;
};

struct GpsStatus {
  bool enabled = false;
  bool configured = false;
  int8_t rx_pin = -1;
  int8_t tx_pin = -1;
  uint32_t baud = 9600;
  uint32_t rx_bytes = 0;
  uint32_t sentence_count = 0;
  uint32_t valid_sentence_count = 0;
  uint32_t failed_checksum_count = 0;
  bool gps_ok = false;
  uint8_t fix_type = 0;
  bool has_fix = false;
  bool valid_location = false;
  uint8_t sats = 0;
  float hdop = 0.0f;
  double lat = 0.0;
  double lon = 0.0;
  float altitude_m = 0.0f;
  float speed_kmph = 0.0f;
  float course_deg = 0.0f;
  unsigned long age_ms = 0;
  unsigned long last_update_ms = 0;
  unsigned long last_byte_ms = 0;
  char last_error[32] = "";
};

struct DepthStatus {
  bool present = false;
  bool ok = false;
  bool has_reading = false;
  int8_t trig_pin = -1;
  int8_t echo_pin = -1;
  float raw_cm = 0.0f;
  float filtered_cm = 0.0f;
  float depth_m = 0.0f;
  uint32_t samples = 0;
  uint32_t read_errors = 0;
  uint32_t rejected = 0;
  unsigned long age_ms = 0;
  unsigned long last_read_ms = 0;
  uint8_t echo_idle = 0;
  uint8_t gpio18_idle = 0;
  uint8_t gpio19_idle = 0;
  char status[16] = "not_ready";
};
