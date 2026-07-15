#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

class EventLog;
class FcMavlinkLink;

struct BenchActuatorStatus {
  bool enabled = false;
  bool fc_connected = false;
  bool safety_confirm_required = true;
  bool motor_test_allowed = false;
  bool rudder_test_allowed = false;
  char last_command[32] = "";
  char last_ack_result[48] = "";
  char last_error[64] = "";
  char active_test[16] = "OFF";  // OFF / MOTOR / RUDDER / KILL
  uint16_t rudder_trim_pwm = 1500;
  uint16_t rudder_min_pwm = 1300;
  uint16_t rudder_max_pwm = 1700;
  uint8_t motor_max_percent = 10;
  uint32_t motor_max_duration_ms = 3000;
};

class BenchActuatorTest {
 public:
  void begin(EventLog* log, FcMavlinkLink* fc);
  void update(unsigned long now_ms);
  void toJson(JsonDocument& doc) const;
  const BenchActuatorStatus& status() const { return status_; }

  bool rudderTest(uint8_t servo, uint16_t pwm, uint32_t duration_ms, const char* confirm,
                  String& error);
  bool motorTest(uint8_t motor, uint8_t throttle_percent, uint32_t duration_ms,
                 const char* confirm, String& error);
  bool kill(String& error);

 private:
  void refreshFc();
  bool ensureReady(String& error);
  void scheduleReturn(unsigned long now_ms, uint8_t servo, uint16_t trim_pwm,
                      uint32_t duration_ms);

  EventLog* log_ = nullptr;
  FcMavlinkLink* fc_ = nullptr;
  BenchActuatorStatus status_{};

  bool pending_return_ = false;
  uint8_t pending_servo_ = 1;
  uint16_t pending_trim_pwm_ = 1500;
  unsigned long return_at_ms_ = 0;
  unsigned long motor_clear_at_ms_ = 0;
};
