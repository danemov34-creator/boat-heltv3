#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

// VESC gateway telemetry snapshot (read-only). No motor-command fields.

struct VescStatus {
  bool enabled = false;
  bool configured = false;
  bool uart_ready = false;
  const char* transport = "uart";
  const char* protocol = "vesc_telemetry_json_lines_v0";
  int rx_pin = -1;
  int tx_pin = -1;
  int uart_num = -1;
  uint32_t baud = 0;

  bool gateway_detected = false;
  char gateway_id[32] = "";
  char vehicle_id[24] = "";
  char fw[24] = "";

  bool online = false;
  float vin = 0.0f;
  float battery_current = 0.0f;  // ib
  float motor_current = 0.0f;    // im
  float input_power = 0.0f;
  float duty = 0.0f;
  int32_t erpm = 0;
  float temp_mos = 0.0f;
  float temp_motor = 0.0f;
  float ah = 0.0f;
  float wh = 0.0f;
  int32_t tach = 0;
  int fault_code = 0;

  bool ble_connected = false;
  bool config_session = false;
  bool polling = false;
  bool polling_paused = false;

  unsigned long age_ms = 0;
  unsigned long last_telemetry_ms = 0;
  unsigned long last_hello_ms = 0;
  unsigned long last_status_ms = 0;

  uint32_t crc_errors = 0;
  uint32_t frame_errors = 0;
  uint32_t rx_lines = 0;
  uint32_t rx_bytes = 0;
  uint32_t parse_errors = 0;
  uint32_t oversized_lines = 0;
  uint32_t rejected_motor_cmds = 0;
  uint32_t seq = 0;

  // "gateway_poll" | "vesc_tool" | ""
  char source[16] = "";
  char last_rx_type[32] = "";
  char last_error[48] = "";

  // Change-detection baselines (internal; exposed via toJson as last_fault).
  int last_fault = 0;
  bool last_config_session = false;
};
