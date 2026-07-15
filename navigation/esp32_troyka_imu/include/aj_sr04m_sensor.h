#pragma once

#include "depth_filter.h"
#include "sensor_config.h"
#include "sensor_types.h"

class AjSr04mSensor {
 public:
  bool begin();
  bool read(unsigned long now_ms);
  void resetStats();

  const DepthStatus& status() const { return status_; }

 private:
  bool readRawCm(float& raw_cm);
  bool pingOnce(int8_t trig, int8_t echo, float& raw_cm, uint8_t& echo_idle);
  void applyPins(int8_t trig, int8_t echo);
  void setStatus(const char* status, bool ok);

  DepthFilter filter_;
  DepthStatus status_{};
  unsigned long last_ping_ms_ = 0;
  int8_t trig_pin_ = ESP32_DEPTH_TRIG_PIN;
  int8_t echo_pin_ = ESP32_DEPTH_ECHO_PIN;
};
