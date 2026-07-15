#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "gps_neo.h"
#include "imu_types.h"

class NavBusOut {
 public:
  void begin();
  void update(unsigned long now_ms, const GpsNeo& gps, const ImuStatus& imu);

 private:
  void emitLine(JsonDocument& doc);
  void emitHb(unsigned long now_ms);
  void emitGps(const GpsStatus& gps);
  void emitImu(const ImuStatus& imu);
  void emitStatus(const GpsStatus& gps, const ImuStatus& imu);

  HardwareSerial* serial_ = nullptr;
  bool ready_ = false;
  uint32_t mid_seq_ = 0;
  unsigned long boot_ms_ = 0;
  unsigned long last_hb_ms_ = 0;
  unsigned long last_gps_ms_ = 0;
  unsigned long last_imu_ms_ = 0;
  unsigned long last_status_ms_ = 0;
};
