#pragma once

#include <Arduino.h>

struct SensorStats {
  unsigned long boot_ms = 0;
  uint32_t tx_count = 0;
  uint32_t rx_lines = 0;
  uint32_t parse_errors = 0;
  char last_command[24] = "";
};

struct MagBusDebug {
  bool bus_ready = false;
  uint8_t miso_idle = 0;
  uint8_t cs_pin_level = 0;
  bool nop_xfer_ok = false;
  uint8_t nop_status = 0;
  uint8_t nop_rx[4] = {};
  bool reset_xfer_ok = false;
  uint8_t reset_status = 0;
  bool nop2_xfer_ok = false;
  uint8_t nop2_status = 0;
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
