#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

class PultInputDriver {
 public:
  virtual ~PultInputDriver() = default;
  virtual bool begin() = 0;
  virtual void update(uint32_t nowMs) = 0;
  virtual bool isSupported() const = 0;
  virtual bool isConnected() const = 0;
  virtual bool hasFreshInput(uint32_t nowMs) const = 0;
  virtual int16_t throttle() const = 0;
  virtual int16_t steering() const = 0;
  virtual int16_t aux1() const = 0;
  virtual int16_t aux2() const = 0;
  virtual const char* name() const = 0;
  virtual const char* status() const = 0;
  virtual const char* lastError() const { return ""; }
  virtual void appendDiagnostics(JsonObject obj, uint32_t nowMs) const { (void)obj; (void)nowMs; }
};
