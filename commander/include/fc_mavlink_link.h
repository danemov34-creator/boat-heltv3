#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "fc_mavlink_config.h"

class EventLog;

struct FcMavlinkStatus {
  bool enabled = false;
  int uart_num = 0;
  int tx_pin = 0;
  int rx_pin = 0;
  uint32_t baud = 0;
  bool connected = false;
  unsigned long last_heartbeat_ms = 0;
  unsigned long heartbeat_age_ms = 0;
  uint32_t rx_count = 0;
  uint32_t rx_bytes = 0;
  uint32_t parse_errors = 0;
  uint32_t dropped_frames = 0;
  uint8_t mav_sysid = 0;
  uint8_t mav_compid = 0;
  uint8_t autopilot = 0;
  uint8_t vehicle_type = 0;
  uint8_t base_mode = 0;
  uint32_t custom_mode = 0;
  bool armed = false;
  uint8_t system_status = 0;
  float battery_voltage_v = 0.0f;
  float battery_current_a = 0.0f;
  int8_t battery_remaining_pct = -1;
  uint8_t gps_fix_type = 0;
  uint8_t gps_sats = 0;
  String last_status_text;
  String last_error;
};

struct FcCommandAck {
  bool valid = false;
  uint16_t command = 0;
  uint8_t result = 255;  // MAV_RESULT
  unsigned long rx_ms = 0;
};

struct FcParamEntry {
  char id[17] = {};
  float value = 0.0f;
  uint8_t type = 9;  // MAV_PARAM_TYPE_REAL32
  uint16_t index = 0;
};

struct FcArduLive {
  uint16_t rc[18] = {};
  uint8_t rc_count = 0;
  uint8_t rc_rssi = 255;
  unsigned long rc_ms = 0;
  uint16_t servo[16] = {};
  uint8_t servo_port = 0;
  unsigned long servo_ms = 0;
};

class FcMavlinkLink {
 public:
  static constexpr size_t kMaxStoredParams = 420;

  bool begin(EventLog* log);
  void update(unsigned long now_ms);
  void resetStats();
  const FcMavlinkStatus& status() const { return status_; }
  void toJson(JsonDocument& doc) const;

  // Outbound COMMAND_LONG (bench actuator only; not LoRa/manual).
  bool sendCommandLong(uint16_t command, float p1, float p2, float p3, float p4, float p5,
                       float p6, float p7, uint8_t confirmation = 0);
  bool sendDoSetServo(uint8_t servo_instance, uint16_t pwm);
  bool sendDoMotorTest(uint8_t motor_instance, uint8_t throttle_percent, float timeout_s);
  // MAVLink MANUAL_CONTROL (69): x/y/r int16 (-1000..1000), z throttle 0..1000.
  bool sendManualControl(int16_t x, int16_t y, uint16_t z, int16_t r, uint16_t buttons = 0);
  const FcCommandAck& lastAck() const { return last_ack_; }
  void clearLastAck() { last_ack_ = FcCommandAck{}; }

  // Mission Planner–like ARDU helpers (params + RC + servo streams).
  bool requestParamList(String& error);
  bool requestParamByName(const char* id, String& error);
  bool setParam(const char* id, float value, int type, String& error);
  bool saveParams(String& error);
  bool startArduStreams(String& error);
  const FcArduLive& arduLive() const { return live_; }
  uint16_t storedParamCount() const { return param_count_; }
  uint16_t fcParamTotal() const { return fc_param_total_; }
  bool paramsFetchActive() const { return params_fetch_active_; }
  void getArduStatusJson(JsonDocument& doc) const;
  void getArduParamsJson(JsonDocument& doc, const char* group) const;
  const FcParamEntry* findParam(const char* id) const;

 private:
  EventLog* log_ = nullptr;
  FcMavlinkStatus status_;
  HardwareSerial* serial_ = nullptr;
  bool uart_ready_ = false;
  bool was_connected_ = false;
  bool logged_heartbeat_ = false;
  FcCommandAck last_ack_{};
  uint8_t seq_ = 0;

  uint8_t rx_buf_[320];
  size_t rx_len_ = 0;

  FcParamEntry params_[kMaxStoredParams];
  uint16_t param_count_ = 0;
  uint16_t fc_param_total_ = 0;
  uint16_t fc_param_seen_ = 0;
  bool params_fetch_active_ = false;
  unsigned long params_fetch_start_ms_ = 0;
  FcArduLive live_;

  static uint16_t mavlinkCrc(const uint8_t* data, size_t len, uint8_t crc_extra);
  void processByte(uint8_t b, unsigned long now_ms);
  void handleFrame(const uint8_t* payload, uint8_t len, uint32_t msgid, uint8_t sysid,
                   uint8_t compid, unsigned long now_ms);
  void updateConnection(unsigned long now_ms);
  void logInfoOnce(const char* msg);
  bool writeFrame(uint32_t msgid, const uint8_t* payload, uint8_t payload_len, uint8_t crc_extra);
  bool targetReady(String& error) const;
  static bool keepParamId(const char* id);
  static bool paramMatchesGroup(const char* id, const char* group);
  void upsertParam(const char* id, float value, uint8_t type, uint16_t index);
  bool setMessageInterval(uint32_t msgid, int32_t interval_us);
};
