#pragma once

#include <ArduinoJson.h>

#include "pult_input_driver.h"
#include "pult_input_status.h"
#include "usb_hid_pult_input.h"

class PultInputManager {
 public:
  bool begin();
  void update(uint32_t nowMs);

  bool selectDriver(const char* name, String& error_out);
  const char* activeDriverName() const;
  const char* driverLastError(const char* name) const;

  bool setVirtualInput(int16_t throttle, int16_t steering, int16_t aux1, int16_t aux2,
                       uint32_t nowMs);

  bool getHidMappingJson(JsonDocument& doc) const;
  bool setHidMapping(const JsonObject obj, String& error_out);
  void resetHidMapping();
  void calibrateHidNeutral();
  const char* usbStatusLine() const;

  bool isConnected() const;
  bool hasFreshInput(uint32_t nowMs) const;
  int16_t throttle() const;
  int16_t steering() const;
  int16_t aux1() const;
  int16_t aux2() const;

  String blockReason(uint32_t nowMs) const;
  String detectionBlockReason(uint32_t nowMs) const;
  PultInputStatus getInputStatus(uint32_t nowMs) const;
  bool isDriverAvailable(const char* name) const;
  uint32_t reportCount() const;
  void resetReportCount();
  void getStatusJson(JsonDocument& doc, uint32_t nowMs) const;

  uint32_t inputCount() const { return input_count_; }
  uint32_t timeoutCount() const { return timeout_count_; }
  void noteTimeout() { ++timeout_count_; }

  int deadzone() const { return deadzone_; }
  unsigned long inputTimeoutMs() const { return input_timeout_ms_; }

 private:
  PultInputDriver* active_ = nullptr;
  PultInputDriver* web_virtual_ = nullptr;
  PultInputDriver* usb_hid_ = nullptr;
  PultInputDriver* serial_crsf_ = nullptr;
  uint32_t input_count_ = 0;
  uint32_t timeout_count_ = 0;
  uint32_t last_input_ms_ = 0;
  int deadzone_ = 40;
  unsigned long input_timeout_ms_ = 500;
};
