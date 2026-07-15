#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
class UsbHidBackend {
 public:
  virtual ~UsbHidBackend() = default;

  virtual bool begin() = 0;
  virtual void update(uint32_t nowMs) = 0;
  virtual bool isSupported() const = 0;
  virtual bool isHostEnabled() const = 0;
  virtual bool isDeviceConnected() const = 0;
  virtual bool hasFreshReport(uint32_t nowMs) const = 0;

  virtual const uint8_t* lastReportData() const = 0;
  virtual size_t lastReportLen() const = 0;
  virtual uint32_t reportCount() const = 0;
  virtual void resetReportCount() = 0;
  virtual uint32_t parseErrorCount() const = 0;
  virtual uint32_t disconnectCount() const = 0;
  virtual uint32_t lastReportMs() const = 0;

  virtual uint8_t axisCount() const = 0;
  virtual uint8_t buttonCount() const = 0;
  virtual uint8_t hatCount() const = 0;

  virtual const char* hostPowerState() const = 0;
  virtual bool vbusKnown() const = 0;
  virtual bool vbusPresent() const = 0;
  virtual void lastReportHexPreview(char* out, size_t out_len) const = 0;

  virtual uint16_t vid() const = 0;
  virtual uint16_t pid() const = 0;
  virtual const char* manufacturer() const = 0;
  virtual const char* product() const = 0;

  virtual const char* backendName() const = 0;
  virtual const char* backendVersion() const = 0;
  virtual const char* implementationName() const = 0;
  virtual const char* status() const = 0;
  virtual const char* lastError() const = 0;

  virtual void appendHostDiagnostics(JsonObject obj) const = 0;
  virtual void resetHostStats() = 0;
  virtual const char* diagnosis() const = 0;
};

UsbHidBackend& usbHidBackendInstance();

const char* usbHidBackendEnvName();
const char* usbHidBackendSelectedName();
