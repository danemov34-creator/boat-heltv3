#pragma once

#include "sensor_types.h"

#include <ArduinoJson.h>

class SensorProtocol {
 public:
  void resetMid();
  bool emitSensorStatus(JsonDocument& doc, const MagnetometerStatus& mag, unsigned long uptime_ms) const;
  bool emitMagRaw(JsonDocument& doc, const MagnetometerStatus& mag) const;
  bool emitHelp(JsonDocument& doc) const;

 private:
  mutable uint32_t mid_seq_ = 0;
  void fillEnvelope(JsonDocument& doc) const;
  void fillMagnetometer(JsonObject mag_obj, const MagnetometerStatus& mag) const;
};
