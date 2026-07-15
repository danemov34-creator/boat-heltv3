#pragma once

#include "sensor_protocol.h"
#include "sensor_serial.h"
#include "sensor_types.h"
#include "sensors/troyka_mag_sensor.h"

class SensorApp {
 public:
  void setup();
  void loop();

  void handleCommand(const char* cmd);
  void emitSensorStatusOnce(bool to_usb);
  void requestMagInit();
  void advanceMagScan(unsigned long budget_ms);
  SensorStats& stats() { return stats_; }

 private:
  void updateMag(unsigned long now_ms);
  void maybeEmitPeriodic(unsigned long now_ms);
  void updateLed(unsigned long now_ms);
  void refreshMagAge(unsigned long now_ms);

  SensorProtocol protocol_;
  SensorSerial serial_;
  TroykaMagSensor magnetometer_;
  SensorStats stats_;

  unsigned long last_status_ms_ = 0;
  unsigned long last_raw_ms_ = 0;
  unsigned long last_led_ms_ = 0;
  bool led_on_ = false;
  bool raw_enabled_ = false;
  bool mag_inited_ = false;
  bool mag_scan_active_ = false;
};
