#pragma once

#include <ArduinoJson.h>

#include "link_types.h"

class LinkDriver {
 public:
  virtual ~LinkDriver() = default;
  virtual const char* name() const = 0;
  virtual const char* transport() const = 0;
  virtual bool begin() { return true; }
  virtual void update() {}
  virtual bool isEnabled() const { return enabled_; }
  virtual bool isAvailable() const = 0;
  virtual LinkCapabilities capabilities() const = 0;
  virtual void refreshMetrics(LinkMetrics& out) const = 0;
  virtual bool sendLine(const String& line, const char* type_hint, String& error_out) = 0;
  virtual bool applyConfig(const JsonObjectConst& cfg, JsonObject& applied, String& error_out) = 0;
  virtual void resetStats() = 0;
  virtual bool supportsRangeTest() const { return capabilities().range_test; }
  virtual void noteRx(int rssi, float snr) { (void)rssi; (void)snr; }
  virtual void notePingRtt(unsigned long rtt_ms) { (void)rtt_ms; }

 protected:
  bool enabled_ = true;
};
