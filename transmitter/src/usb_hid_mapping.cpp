#include "usb_hid_mapping.h"

#include <cstring>

namespace {

int32_t clampAxisRaw(const int32_t v, const int minv, const int maxv) {
  if (v < minv) return minv;
  if (v > maxv) return maxv;
  return v;
}
}  // namespace

int16_t normalizeHidAxis(int32_t raw, const HidMappingConfig& cfg, const bool invert) {
  raw = clampAxisRaw(raw, cfg.axis_min, cfg.axis_max);
  const int center = cfg.axis_center;
  int16_t out = 0;
  if (raw > center) {
    const int span = cfg.axis_max - center;
    if (span > 0) out = static_cast<int16_t>((raw - center) * 1000 / span);
  } else if (raw < center) {
    const int span = center - cfg.axis_min;
    if (span > 0) out = static_cast<int16_t>((raw - center) * 1000 / span);
  }
  if (invert) out = static_cast<int16_t>(-out);
  if (abs(out) <= cfg.deadzone) return 0;
  if (out < -1000) return -1000;
  if (out > 1000) return 1000;
  return out;
}

int32_t hidRawAxisValue(const HidRawAxes& axes, const char* name) {
  if (!name) return 0;
  if (strcmp(name, "x") == 0) return axes.x;
  if (strcmp(name, "y") == 0) return axes.y;
  if (strcmp(name, "z") == 0) return axes.z;
  if (strcmp(name, "rx") == 0) return axes.rx;
  if (strcmp(name, "ry") == 0) return axes.ry;
  if (strcmp(name, "rz") == 0) return axes.rz;
  if (strcmp(name, "slider1") == 0) return axes.slider1;
  if (strcmp(name, "slider2") == 0) return axes.slider2;
  return 0;
}

uint8_t hidAxisByteOffset(const HidMappingConfig& cfg, const char* name) {
  if (!name) return 0;
  if (strcmp(name, "x") == 0) return cfg.byte_x;
  if (strcmp(name, "y") == 0) return cfg.byte_y;
  if (strcmp(name, "z") == 0) return cfg.byte_z;
  if (strcmp(name, "rx") == 0) return cfg.byte_rx;
  if (strcmp(name, "ry") == 0) return cfg.byte_ry;
  if (strcmp(name, "rz") == 0) return cfg.byte_rz;
  return 0;
}

void hidMappingToJson(const HidMappingConfig& cfg, JsonObject obj) {
  obj["steering_axis"] = cfg.steering_axis;
  obj["throttle_axis"] = cfg.throttle_axis;
  obj["aux1_axis"] = cfg.aux1_axis;
  obj["aux2_axis"] = cfg.aux2_axis;
  obj["invert_steering"] = cfg.invert_steering;
  obj["invert_throttle"] = cfg.invert_throttle;
  obj["deadzone"] = cfg.deadzone;
  obj["axis_min"] = cfg.axis_min;
  obj["axis_center"] = cfg.axis_center;
  obj["axis_max"] = cfg.axis_max;
  obj["byte_x"] = cfg.byte_x;
  obj["byte_y"] = cfg.byte_y;
  obj["byte_z"] = cfg.byte_z;
  obj["byte_rx"] = cfg.byte_rx;
  obj["byte_ry"] = cfg.byte_ry;
  obj["byte_rz"] = cfg.byte_rz;
}

bool hidMappingFromJson(const JsonObject obj, HidMappingConfig& cfg, String& error_out) {
  if (obj["steering_axis"].is<const char*>()) {
    strlcpy(cfg.steering_axis, obj["steering_axis"] | "x", sizeof(cfg.steering_axis));
  }
  if (obj["throttle_axis"].is<const char*>()) {
    strlcpy(cfg.throttle_axis, obj["throttle_axis"] | "y", sizeof(cfg.throttle_axis));
  }
  if (obj["aux1_axis"].is<const char*>()) {
    strlcpy(cfg.aux1_axis, obj["aux1_axis"] | "rx", sizeof(cfg.aux1_axis));
  }
  if (obj["aux2_axis"].is<const char*>()) {
    strlcpy(cfg.aux2_axis, obj["aux2_axis"] | "ry", sizeof(cfg.aux2_axis));
  }
  cfg.invert_steering = obj["invert_steering"] | cfg.invert_steering;
  cfg.invert_throttle = obj["invert_throttle"] | cfg.invert_throttle;
  cfg.deadzone = obj["deadzone"] | cfg.deadzone;
  cfg.axis_min = obj["axis_min"] | cfg.axis_min;
  cfg.axis_center = obj["axis_center"] | cfg.axis_center;
  cfg.axis_max = obj["axis_max"] | cfg.axis_max;
  if (cfg.axis_max <= cfg.axis_min) {
    error_out = "axis_max must be > axis_min";
    return false;
  }
  cfg.byte_x = obj["byte_x"] | cfg.byte_x;
  cfg.byte_y = obj["byte_y"] | cfg.byte_y;
  cfg.byte_z = obj["byte_z"] | cfg.byte_z;
  cfg.byte_rx = obj["byte_rx"] | cfg.byte_rx;
  cfg.byte_ry = obj["byte_ry"] | cfg.byte_ry;
  cfg.byte_rz = obj["byte_rz"] | cfg.byte_rz;
  error_out = "";
  return true;
}

void hidRawAxesToJson(const HidRawAxes& axes, JsonObject obj) {
  obj["x"] = axes.x;
  obj["y"] = axes.y;
  obj["z"] = axes.z;
  obj["rx"] = axes.rx;
  obj["ry"] = axes.ry;
  obj["rz"] = axes.rz;
  obj["slider1"] = axes.slider1;
  obj["slider2"] = axes.slider2;
}
