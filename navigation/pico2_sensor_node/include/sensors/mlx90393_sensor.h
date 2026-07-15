#pragma once

#include "sensor_types.h"

class Mlx90393Sensor {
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
  bool runBusDebug(MagBusDebug* out);

 private:
  bool beginBus();
  bool transceive(uint8_t wire_addr, const uint8_t* tx, size_t tx_len, uint8_t* rx, size_t rx_len,
                  uint8_t interdelay_ms, uint8_t* status_out);
  bool sendCommand(uint8_t wire_addr, uint8_t cmd, uint8_t* status_out);
  bool probeAddress(uint8_t wire_addr);
  bool probeDevice();
  bool writeRegister(uint8_t wire_addr, uint8_t reg, uint16_t value);
  bool configureDefaults(uint8_t wire_addr);
  bool readMeasurement(uint8_t wire_addr, int16_t& t, int16_t& x, int16_t& y, int16_t& z);
  float convertUt(int16_t raw) const;
  void updateStatusFromRead(unsigned long now_ms, float x, float y, float z, float temp_c);
  void setStatus(const char* status, bool ok);
  void finishDetectNotFound();

  MagnetometerStatus status_{};
  uint8_t wire_addr_ = 0;
  bool configured_ = false;
  bool bus_ready_ = false;
  bool detect_complete_ = false;
  size_t probe_index_ = 0;

  static constexpr uint8_t kAllowedWireAddrs[] = {
      0x18, 0x19, 0x1A, 0x1B, 0x0C, 0x0D, 0x0E, 0x0F,
      0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
  };
  static constexpr size_t kAllowedWireAddrCount =
      sizeof(kAllowedWireAddrs) / sizeof(kAllowedWireAddrs[0]);
  static constexpr uint8_t kAxisAll = 0x0F;
  static constexpr uint8_t kCmdExit = 0x80;
  static constexpr uint8_t kCmdReset = 0xF0;
  static constexpr uint8_t kCmdNop = 0x00;
  static constexpr uint8_t kCmdStartMeas = 0x30;
  static constexpr uint8_t kCmdReadMeas = 0x40;
  static constexpr uint8_t kCmdWriteReg = 0x60;
  static constexpr uint8_t kStatusError = 0x10;
  static constexpr uint8_t kRegAc = 0x02;
  static constexpr uint8_t kSpiPresenceMarker = 0xFF;
};

float computeMagnitudeUt(float x_uT, float y_uT, float z_uT);
