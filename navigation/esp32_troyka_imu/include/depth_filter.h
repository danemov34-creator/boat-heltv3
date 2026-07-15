#pragma once

#include <Arduino.h>

// Median window + EMA smoothing for AJ-SR04M depth readings.
class DepthFilter {
 public:
  float push(float raw_cm);
  float valueCm() const { return ema_init_ ? ema_cm_ : NAN; }
  bool hasValue() const { return ema_init_; }
  void reset();
  uint32_t rejectedCount() const { return rejected_; }

 private:
  bool isValidRaw(float raw_cm) const;
  float computeMedian() const;

  static constexpr size_t kMedianWindow = 5;
  static constexpr float kEmaAlpha = 0.25f;
  static constexpr float kMinCm = 20.0f;
  static constexpr float kMaxCm = 800.0f;
  static constexpr float kMaxJumpCm = 40.0f;

  float median_buf_[kMedianWindow] = {};
  size_t count_ = 0;
  size_t idx_ = 0;
  float ema_cm_ = 0.0f;
  bool ema_init_ = false;
  uint32_t rejected_ = 0;
};
