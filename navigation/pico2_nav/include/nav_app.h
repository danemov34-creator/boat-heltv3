#pragma once

#include "nav_fake_sensors.h"
#include "nav_gps_neo.h"
#include "nav_protocol.h"
#include "nav_serial.h"
#include "nav_types.h"

class NavApp {
 public:
  void setup();
  void loop();

  void handleCommand(const char* cmd);
  void resetStats();
  void sendStatusNow();
  void sendGpsStatusNow();
  void sendPong(const char* ack_mid);
  void emitGpsRaw(const char* line);

  NavStats& stats() { return stats_; }
  const NavStats& stats() const { return stats_; }

 private:
  void updateLed(unsigned long now_ms);
  void maybeEmitPeriodic(unsigned long now_ms);
  NavStatusFlags mergedStatusFlags() const;
  NavSensorSnapshot mergedSensorSnapshot() const;
  bool emit(const JsonDocument& doc);

  NavProtocol protocol_;
  NavSerial serial_;
  NavFakeSensors sensors_;
  NavGpsNeo gps_;
  NavStats stats_;

  unsigned long last_hb_ms_ = 0;
  unsigned long last_status_ms_ = 0;
  unsigned long last_sensor_ms_ = 0;
  unsigned long last_obstacle_ms_ = 0;
  unsigned long last_gps_status_ms_ = 0;
  unsigned long last_led_toggle_ms_ = 0;
  bool led_on_ = false;
};
