#pragma once

#include <ArduinoJson.h>

#include "pult_input_status.h"

// Detection-only USB Host diagnostics facade (no control mapping, no LoRa).
class UsbHidHostDriver {
 public:
  void update(uint32_t nowMs);
  void fillStatus(PultInputStatus& st, uint32_t nowMs) const;
  void resetReportCount();
  void resetHostStats();
  void fillHostStatusJson(JsonDocument& doc) const;
  bool isHostStackRunning() const;
};

UsbHidHostDriver& usbHidHostDriverInstance();
