#pragma once

#include "nav_types.h"

class NavFakeSensors {
 public:
  void begin();
  void update(unsigned long now_ms);
  const NavSensorSnapshot& snapshot() const { return snap_; }
  NavObstacleSummary obstacleSummary() const;
  NavStatusFlags statusFlags() const;

 private:
  NavSensorSnapshot snap_;
  unsigned long start_ms_ = 0;

  float oscillate(unsigned long now_ms, unsigned long period_ms, float center, float amplitude) const;
};
