#pragma once

#include "nav_types.h"

#include <ArduinoJson.h>

class NavProtocol {
 public:
  void resetMid();
  bool emitBoot(JsonDocument& doc) const;
  bool emitHeartbeat(JsonDocument& doc, const NavStats& stats) const;
  bool emitStatus(JsonDocument& doc, const NavStats& stats, const NavStatusFlags& flags) const;
  bool emitGpsStatus(JsonDocument& doc, const GpsStatus& gps) const;
  bool emitGpsRaw(JsonDocument& doc, const char* line) const;
  bool emitSensor(JsonDocument& doc, const NavSensorSnapshot& snap) const;
  bool emitObstacleSummary(JsonDocument& doc, const NavObstacleSummary& obs) const;
  bool emitPong(JsonDocument& doc, const char* ack_mid) const;
  bool emitHelp(JsonDocument& doc) const;
  bool emitError(JsonDocument& doc, const char* reason) const;

  const char* nextMid(char* buf, size_t len) const;

 private:
  mutable uint32_t mid_seq_ = 0;

  void fillEnvelope(JsonDocument& doc, const char* type) const;
};
