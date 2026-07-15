#pragma once

#include <ArduinoJson.h>

struct HidMappingConfig {
  char steering_axis[8] = "x";
  char throttle_axis[8] = "y";
  char aux1_axis[8] = "rx";
  char aux2_axis[8] = "ry";
  bool invert_steering = false;
  bool invert_throttle = true;
  int deadzone = 40;
  int axis_min = 0;
  int axis_center = 127;
  int axis_max = 255;
  uint8_t byte_x = 0;
  uint8_t byte_y = 1;
  uint8_t byte_z = 2;
  uint8_t byte_rx = 3;
  uint8_t byte_ry = 4;
  uint8_t byte_rz = 5;
};

struct HidRawAxes {
  int32_t x = 0;
  int32_t y = 0;
  int32_t z = 0;
  int32_t rx = 0;
  int32_t ry = 0;
  int32_t rz = 0;
  int32_t slider1 = 0;
  int32_t slider2 = 0;
};

int16_t normalizeHidAxis(int32_t raw, const HidMappingConfig& cfg, bool invert);
int32_t hidRawAxisValue(const HidRawAxes& axes, const char* name);
uint8_t hidAxisByteOffset(const HidMappingConfig& cfg, const char* name);
void hidMappingToJson(const HidMappingConfig& cfg, JsonObject obj);
bool hidMappingFromJson(const JsonObject obj, HidMappingConfig& cfg, String& error_out);
void hidRawAxesToJson(const HidRawAxes& axes, JsonObject obj);
