#pragma once

#include <Arduino.h>

struct NavStats {
  unsigned long boot_ms = 0;
  unsigned long tx_count = 0;
  unsigned long rx_lines = 0;
  unsigned long parse_errors = 0;
  unsigned long command_count = 0;
  char last_command[24] = "";
  char last_error[48] = "";
  bool internal_error = false;
};

struct GpsStatus {
  bool enabled = false;
  bool configured = false;
  int8_t uart_num = 0;
  int8_t tx_pin = -1;
  int8_t rx_pin = -1;
  uint32_t baud = 9600;
  uint32_t rx_bytes = 0;
  uint32_t sentence_count = 0;
  uint32_t valid_sentence_count = 0;
  uint32_t failed_checksum_count = 0;
  bool gps_ok = false;
  uint8_t fix_type = 0;
  bool has_fix = false;
  bool valid_location = false;
  bool valid_time = false;
  bool valid_date = false;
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

struct NavSensorSnapshot {
  uint8_t gps_fix = 0;
  uint8_t sats = 0;
  double lat = 0.0;
  double lon = 0.0;
  float front_m = 2.5f;
  float left_m = 2.0f;
  float right_m = 3.0f;
  float baro_hpa = 1013.2f;
  float temp_c = 24.0f;
};

struct NavObstacleSummary {
  float nearest_m = 2.5f;
  float bearing_deg = 0.0f;
  bool front_blocked = false;
  bool left_blocked = false;
  bool right_blocked = false;
  float confidence = 0.8f;
};

struct NavStatusFlags {
  bool sensors_ok = true;
  bool gps_ok = false;
  bool gps_has_fix = false;
  uint8_t gps_sats = 0;
  uint32_t gps_rx_bytes = 0;
  bool lidar_ok = false;
  bool ultrasonic_ok = true;
  bool baro_ok = true;
  bool fake_sensors = true;
};
