#pragma once

#include <Arduino.h>

struct PultInputStatus {
  bool connected = false;
  bool available = false;
  const char* interface_name = "none";
  const char* source = "";
  const char* active_driver = "";
  const char* driver = "";
  uint16_t device_vid = 0;
  uint16_t device_pid = 0;
  const char* manufacturer = "";
  const char* product = "";
  uint32_t report_count = 0;
  uint32_t last_report_ms = 0;
  uint32_t last_seen_ms = 0;
  uint32_t input_age_ms = 0;
  size_t last_report_size = 0;
  uint8_t axis_count = 0;
  uint8_t button_count = 0;
  uint8_t hat_count = 0;
  const char* host_power = "unknown";
  bool vbus_known = false;
  bool vbus_present = false;
  char last_report_hex_preview[32] = "";
  const char* last_error = "";
  bool raw_supported = false;
  bool control_allowed = false;
  bool detection_phase_only = true;
  char block_reason[64] = "";
  char control_block_reason[64] = "";
};

const char* pultInterfaceFromDriver(const char* driver_name, bool usb_host_available);
