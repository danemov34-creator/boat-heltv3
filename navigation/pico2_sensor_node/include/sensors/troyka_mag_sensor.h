#pragma once

#include "sensor_types.h"

class TroykaMagSensor {
 public:
  bool begin();
  bool startDetect();
  bool stepDetect();
  bool isDetectComplete() const { return detect_complete_; }
  bool ensureBus();
  size_t scanAllAddresses(uint8_t* out, size_t max_out);
  size_t rawI2cScan(uint8_t* out, size_t max_out, uint8_t* sda_level, uint8_t* scl_level);
  bool read(unsigned long now_ms);
  void resetStats();

  const MagnetometerStatus& status() const { return status_; }
  bool isAvailable() const { return status_.present; }
  unsigned long lastSampleAgeMs(unsigned long now_ms) const;
  void refreshAge(unsigned long now_ms);

 private:
  bool beginBus();
  bool probeAddress(uint8_t wire_addr);
  bool configureDefaults(uint8_t wire_addr);
  bool readMeasurement(uint8_t wire_addr, int16_t& x, int16_t& y, int16_t& z);
  bool readRegister(uint8_t wire_addr, uint8_t reg, uint8_t& value);
  bool writeRegister(uint8_t wire_addr, uint8_t reg, uint8_t value);
  float convertUt(int16_t raw) const;
  void updateStatusFromRead(unsigned long now_ms, float x, float y, float z);
  void setStatus(const char* status, bool ok);
  void finishDetectNotFound();

  MagnetometerStatus status_{};
  uint8_t wire_addr_ = 0;
  bool configured_ = false;
  bool bus_ready_ = false;
  bool detect_complete_ = false;
  size_t probe_index_ = 0;

  static constexpr uint8_t kAllowedWireAddrs[] = {0x1C, 0x1E};
  static constexpr size_t kAllowedWireAddrCount =
      sizeof(kAllowedWireAddrs) / sizeof(kAllowedWireAddrs[0]);
  static constexpr uint8_t kWhoAmIReg = 0x0F;
  static constexpr uint8_t kWhoAmIValue = 0x3D;
  static constexpr uint8_t kCtrlReg1 = 0x20;
  static constexpr uint8_t kCtrlReg2 = 0x21;
  static constexpr uint8_t kCtrlReg3 = 0x22;
  static constexpr uint8_t kOutXL = 0x28;
  static constexpr float kSens4Gauss = 6842.0f;
};

float computeMagnitudeUt(float x_uT, float y_uT, float z_uT);
