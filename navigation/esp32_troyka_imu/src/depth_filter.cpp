#include "depth_filter.h"

#include <math.h>

namespace {

float medianOf(float* values, size_t count) {
  float sorted[5];
  if (count > 5) count = 5;
  for (size_t i = 0; i < count; ++i) sorted[i] = values[i];
  for (size_t i = 1; i < count; ++i) {
    const float key = sorted[i];
    size_t j = i;
    while (j > 0 && sorted[j - 1] > key) {
      sorted[j] = sorted[j - 1];
      --j;
    }
    sorted[j] = key;
  }
  if (count == 0) return NAN;
  if (count % 2 == 1) return sorted[count / 2];
  return (sorted[count / 2 - 1] + sorted[count / 2]) * 0.5f;
}

}  // namespace

void DepthFilter::reset() {
  count_ = 0;
  idx_ = 0;
  ema_cm_ = 0.0f;
  ema_init_ = false;
  rejected_ = 0;
  for (size_t i = 0; i < kMedianWindow; ++i) median_buf_[i] = 0.0f;
}

bool DepthFilter::isValidRaw(const float raw_cm) const {
  return !isnan(raw_cm) && raw_cm >= kMinCm && raw_cm <= kMaxCm;
}

float DepthFilter::computeMedian() const {
  float tmp[5];
  const size_t n = count_ > 5 ? 5 : count_;
  for (size_t i = 0; i < n; ++i) tmp[i] = median_buf_[i];
  return medianOf(tmp, n);
}

float DepthFilter::push(float raw_cm) {
  if (!isValidRaw(raw_cm)) {
    ++rejected_;
    return ema_init_ ? ema_cm_ : NAN;
  }

  if (ema_init_ && fabsf(raw_cm - ema_cm_) > kMaxJumpCm) {
    ++rejected_;
    return ema_cm_;
  }

  median_buf_[idx_] = raw_cm;
  idx_ = (idx_ + 1) % kMedianWindow;
  if (count_ < kMedianWindow) ++count_;

  const float med = computeMedian();
  if (!ema_init_) {
    ema_cm_ = med;
    ema_init_ = true;
  } else {
    ema_cm_ = kEmaAlpha * med + (1.0f - kEmaAlpha) * ema_cm_;
  }
  return ema_cm_;
}
