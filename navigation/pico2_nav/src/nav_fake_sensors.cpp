#include "nav_fake_sensors.h"

#include "nav_config.h"

#include <math.h>

void NavFakeSensors::begin() {
  start_ms_ = millis();
  snap_ = NavSensorSnapshot{};
  snap_.front_m = 2.5f;
  snap_.left_m = 2.0f;
  snap_.right_m = 3.0f;
  snap_.baro_hpa = 1013.2f;
  snap_.temp_c = 24.0f;
}

float NavFakeSensors::oscillate(unsigned long now_ms, unsigned long period_ms, float center,
                                float amplitude) const {
  const float phase = (2.0f * static_cast<float>(M_PI) * static_cast<float>(now_ms - start_ms_)) /
                      static_cast<float>(period_ms);
  return center + amplitude * sinf(phase);
}

void NavFakeSensors::update(unsigned long now_ms) {
  snap_.front_m = oscillate(now_ms, 8000, 2.5f, 1.0f);
  snap_.left_m = oscillate(now_ms, 9500, 2.0f, 1.0f);
  snap_.right_m = oscillate(now_ms, 11000, 3.0f, 1.0f);
  snap_.baro_hpa = oscillate(now_ms, 30000, 1013.2f, 1.0f);
  snap_.temp_c = oscillate(now_ms, 45000, 24.0f, 0.5f);
}

NavObstacleSummary NavFakeSensors::obstacleSummary() const {
  NavObstacleSummary obs;
  obs.front_blocked = snap_.front_m < kBlockDistanceM;
  obs.left_blocked = snap_.left_m < kBlockDistanceM;
  obs.right_blocked = snap_.right_m < kBlockDistanceM;
  obs.nearest_m = snap_.front_m;
  if (snap_.left_m < obs.nearest_m) obs.nearest_m = snap_.left_m;
  if (snap_.right_m < obs.nearest_m) obs.nearest_m = snap_.right_m;
  obs.bearing_deg = 0.0f;
  obs.confidence = 0.8f;
  return obs;
}

NavStatusFlags NavFakeSensors::statusFlags() const {
  NavStatusFlags flags;
  flags.sensors_ok = true;
  flags.lidar_ok = false;
  flags.ultrasonic_ok = true;
  flags.baro_ok = true;
  flags.fake_sensors = NAV_FAKE_SENSORS;
  return flags;
}
