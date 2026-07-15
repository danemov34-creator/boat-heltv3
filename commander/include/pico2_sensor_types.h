#pragma once

#include <ArduinoJson.h>

struct CmdMagnetometerStatus {
  bool present = false;
  bool ok = false;
  char status[24] = "pico2_not_seen";
  char address[8] = "";
  char bus[16] = "pico2_i2c";
  bool calibrated = false;
  char calibration_state[24] = "uncalibrated";
  float x_uT = 0.0f;
  float y_uT = 0.0f;
  float z_uT = 0.0f;
  float magnitude_uT = 0.0f;
  float temperature_c = 0.0f;
  unsigned long age_ms = 0;
  uint32_t samples = 0;
  uint32_t read_errors = 0;
  bool saturated = false;
  bool used_for_heading = false;
  bool used_for_control = false;
  bool has_reading = false;
};

struct Pico2SensorNodeStatus {
  bool seen = false;
  char node_id[32] = "";
  unsigned long last_seen_ms = 0;
  unsigned long last_update_ms = 0;
  CmdMagnetometerStatus magnetometer;
};

const char* magnetometerSensorSummary(const Pico2SensorNodeStatus& node);
void fillMagnetometerPassportJson(JsonObject mag, const Pico2SensorNodeStatus& node);
void fillMagnetometerVehicleJson(JsonObject mag, const Pico2SensorNodeStatus& node);
void fillMagCompactJson(JsonObject mg, const Pico2SensorNodeStatus& node);
void fillMagNotSeenJson(JsonObject mag);
void fillMagNotSeenVehicleJson(JsonObject mag);
