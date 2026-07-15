#pragma once

#include <ArduinoJson.h>

#include "pult_input_driver.h"
#include "usb_hid_mapping.h"

class UsbHidPultInput : public PultInputDriver {
 public:
  bool begin() override;
  void update(uint32_t nowMs) override;
  bool isSupported() const override;
  bool isConnected() const override;
  bool hasFreshInput(uint32_t nowMs) const override;
  int16_t throttle() const override;
  int16_t steering() const override;
  int16_t aux1() const override;
  int16_t aux2() const override;
  const char* name() const override { return "usb_hid"; }
  const char* status() const override;
  const char* lastError() const override { return last_error_; }

  void appendDiagnostics(JsonObject obj, uint32_t nowMs) const;

  const HidMappingConfig& mapping() const { return mapping_; }
  HidMappingConfig& mapping() { return mapping_; }
  void resetMappingDefaults();
  void calibrateNeutral();
  void applyNormalizedFromRaw();

  bool usbHostEnabled() const;
  bool usbHidCompiled() const;

 private:
  HidMappingConfig mapping_;
  HidRawAxes raw_axes_;
  int16_t throttle_ = 0;
  int16_t steering_ = 0;
  int16_t aux1_ = 0;
  int16_t aux2_ = 0;
  uint32_t last_input_ms_ = 0;
  char last_error_[96] = "";
  char last_report_hex_[96] = "";

  void setLastError(const char* msg);
  void syncFromBackend(uint32_t nowMs);
  void parseGenericReport(const uint8_t* data, size_t len);
};

UsbHidPultInput& usbHidPultInputInstance();
