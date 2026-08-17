#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

struct NavStatus {
  bool enabled = false;
  bool configured = false;
  bool connected = false;
  const char* transport = "uart";
  const char* protocol = "navbus_json_lines_v0";
  int rx_pin = -1;
  int tx_pin = -1;
  uint32_t baud = 0;
  unsigned long heartbeat_age_ms = 0;
  unsigned long last_hb_ms = 0;
  uint32_t rx_count = 0;
  uint32_t rx_bytes = 0;
  uint32_t parse_errors = 0;
  uint32_t oversized_lines = 0;
  char last_rx_type[24] = "";
  char last_error[48] = "";
  char nav_id[32] = "";
  char vehicle_id[24] = "";
  bool gps_ok = false;
  bool gps_has_fix = false;
  bool gps_location_valid = false;
  uint8_t gps_fix = 0;
  uint8_t gps_sats = 0;
  uint32_t gps_seq = 0;
  unsigned long gps_source_uptime_ms = 0;
  unsigned long gps_source_age_ms = 0;
  unsigned long gps_age_ms = 0;
  unsigned long last_gps_ms = 0;
  double lat = 0.0;
  double lon = 0.0;
  float alt_m = 0.0f;
  float hdop = 99.99f;
  float speed_kmph = 0.0f;
  float course_deg = 0.0f;
  bool imu_ok = false;
  float roll_deg = 0.0f;
  float pitch_deg = 0.0f;
  float yaw_deg = 0.0f;
  float ax = 0.0f;
  float ay = 0.0f;
  float az = 0.0f;
  float gx = 0.0f;
  float gy = 0.0f;
  float gz = 0.0f;
  bool ultrasonic_ok = false;
  bool sensors_ok = false;
};
