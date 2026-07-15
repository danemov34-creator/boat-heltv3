#pragma once

#include "aj_sr04m_sensor.h"
#include "gps_neo.h"
#include "navbus_out_link.h"
#include "sensor_types.h"
#include "troyka_imu_sensor.h"
#include "troyka_mag_sensor.h"

class SensorApp {
 public:
  void setup();
  void loop();
  void emitGpsRaw(const char* line);

 private:
  void requestMagInit();
  void restartMagDetect(unsigned long budget_ms);
  void advanceMagScan(unsigned long budget_ms);
  void refreshMagAge(unsigned long now_ms);
  void updateMag(unsigned long now_ms);
  void updateImu(unsigned long now_ms);
  void updateDepth(unsigned long now_ms);
  void emitSensorStatusOnce();
  void emitGpsStatusOnce();
  void emitDepthStatusOnce();
  void maybeEmitPeriodic(unsigned long now_ms);
  void updateImuLed(unsigned long now_ms);
  void updateGpsLed(unsigned long now_ms);
  void handleCommandLine(const char* line);
  void dispatchCommand(const char* cmd);
  void emitBoot();
  void emitHelp();

  TroykaMagSensor magnetometer_;
  TroykaImuSensor imu_;
  GpsNeo gps_;
  AjSr04mSensor depth_;
  NavBusOut navbus_;
  SensorStats stats_{};
  bool mag_inited_ = false;
  bool mag_scan_active_ = false;
  bool imu_inited_ = false;
  bool mag_raw_enabled_ = false;
  bool gps_raw_enabled_ = false;
  bool imu_led_on_ = false;
  bool gps_led_on_ = false;
  unsigned long last_imu_led_ms_ = 0;
  unsigned long last_gps_led_ms_ = 0;
  unsigned long last_status_ms_ = 0;
  unsigned long last_gps_status_ms_ = 0;
  unsigned long last_depth_status_ms_ = 0;
  unsigned long last_mag_raw_ms_ = 0;
  char cmd_buf_[96] = {};
  size_t cmd_len_ = 0;
};
