#pragma once

#include <TinyGPSPlus.h>

#include "sensor_types.h"

class SensorApp;

class GpsNeo {
 public:
  bool begin();
  void poll(SensorApp* app);
  void resetStats();

  const GpsStatus& status() const { return status_; }
  bool recentBytes(unsigned long now_ms) const;
  unsigned long fixAcquireMs() const { return fix_acquire_ms_; }

  void setRawEcho(bool enabled) { raw_echo_ = enabled; }
  bool rawEcho() const { return raw_echo_; }

 private:
  void finalizeSentence(SensorApp* app);
  void updateDerivedStatus(unsigned long now_ms);
  uint8_t deriveFixType();

  GpsStatus status_{};
  TinyGPSPlus parser_;
  bool raw_echo_ = false;
  bool configured_ = false;
  bool had_fix_ = false;
  unsigned long fix_acquire_ms_ = 0;

  static constexpr size_t kLineCap = 96;
  char line_buf_[kLineCap];
  size_t line_len_ = 0;
  bool sentence_had_valid_ = false;
};
