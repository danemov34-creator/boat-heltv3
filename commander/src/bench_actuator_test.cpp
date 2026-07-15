#include "bench_actuator_test.h"

#include "bench_actuator_config.h"
#include "event_log.h"
#include "fc_mavlink_link.h"

#include <string.h>

void BenchActuatorTest::begin(EventLog* log, FcMavlinkLink* fc) {
  log_ = log;
  fc_ = fc;
  status_ = BenchActuatorStatus{};
  status_.enabled = kBenchActuatorTestEnabled;
  status_.rudder_trim_pwm = kBenchRudderTrimPwm;
  status_.rudder_min_pwm = kBenchRudderHardMinPwm;
  status_.rudder_max_pwm = kBenchRudderHardMaxPwm;
  status_.motor_max_percent = kBenchMotorHardMaxPercent;
  status_.motor_max_duration_ms = kBenchMotorMaxDurationMs;
  strlcpy(status_.active_test, "OFF", sizeof(status_.active_test));
}

void BenchActuatorTest::refreshFc() {
  if (!fc_) {
    status_.fc_connected = false;
    status_.motor_test_allowed = false;
    status_.rudder_test_allowed = false;
    return;
  }
  status_.fc_connected = fc_->status().connected;
  status_.motor_test_allowed = status_.enabled && status_.fc_connected;
  status_.rudder_test_allowed = status_.enabled && status_.fc_connected;
}

void BenchActuatorTest::update(const unsigned long now_ms) {
  refreshFc();
  if (fc_ && fc_->lastAck().valid) {
    const FcCommandAck& ack = fc_->lastAck();
    if (ack.result == 0) {
      strlcpy(status_.last_ack_result, "accepted", sizeof(status_.last_ack_result));
    } else {
      snprintf(status_.last_ack_result, sizeof(status_.last_ack_result), "denied:%u",
               static_cast<unsigned>(ack.result));
      strlcpy(status_.last_error, "autopilot_denied", sizeof(status_.last_error));
    }
  }
  if (motor_clear_at_ms_ > 0 && now_ms >= motor_clear_at_ms_ &&
      strcmp(status_.active_test, "MOTOR") == 0) {
    strlcpy(status_.active_test, "OFF", sizeof(status_.active_test));
    motor_clear_at_ms_ = 0;
  }
  if (!pending_return_) return;
  if (now_ms < return_at_ms_) return;
  pending_return_ = false;
  if (fc_) {
    fc_->sendDoSetServo(pending_servo_, pending_trim_pwm_);
  }
  strlcpy(status_.active_test, "OFF", sizeof(status_.active_test));
  strlcpy(status_.last_command, "rudder_return_trim", sizeof(status_.last_command));
}

void BenchActuatorTest::scheduleReturn(const unsigned long now_ms, const uint8_t servo,
                                       const uint16_t trim_pwm, const uint32_t duration_ms) {
  pending_return_ = true;
  pending_servo_ = servo;
  pending_trim_pwm_ = trim_pwm;
  return_at_ms_ = now_ms + duration_ms;
}

bool BenchActuatorTest::ensureReady(String& error) {
  refreshFc();
  if (!status_.enabled) {
    error = "bench_disabled";
    strlcpy(status_.last_error, "bench_disabled", sizeof(status_.last_error));
    return false;
  }
  if (!status_.fc_connected) {
    error = "fc_not_connected";
    strlcpy(status_.last_error, "fc_not_connected", sizeof(status_.last_error));
    return false;
  }
  return true;
}

bool BenchActuatorTest::rudderTest(const uint8_t servo, const uint16_t pwm,
                                   const uint32_t duration_ms, const char* confirm,
                                   String& error) {
  if (!ensureReady(error)) return false;
  if (!confirm || strcmp(confirm, kBenchRudderConfirm) != 0) {
    error = "confirm_required";
    strlcpy(status_.last_error, "confirm_required", sizeof(status_.last_error));
    return false;
  }
  if (servo < 1 || servo > 16) {
    error = "invalid_servo";
    return false;
  }
  if (pwm < kBenchRudderHardMinPwm || pwm > kBenchRudderHardMaxPwm) {
    error = "pwm_out_of_hard_range";
    strlcpy(status_.last_error, "pwm_out_of_hard_range", sizeof(status_.last_error));
    return false;
  }
  uint32_t dur = duration_ms;
  if (dur == 0) dur = 1000;
  if (dur > 5000) {
    error = "duration_too_long";
    return false;
  }

  if (log_) log_->warn("bench", "bench_rudder_requested");
  fc_->clearLastAck();
  if (!fc_->sendDoSetServo(servo, pwm)) {
    error = "mavlink_send_failed";
    strlcpy(status_.last_error, "mavlink_send_failed", sizeof(status_.last_error));
    return false;
  }

  strlcpy(status_.last_command, "rudder_test", sizeof(status_.last_command));
  strlcpy(status_.active_test, "RUDDER", sizeof(status_.active_test));
  strlcpy(status_.last_ack_result, "sent", sizeof(status_.last_ack_result));
  scheduleReturn(millis(), servo, kBenchRudderTrimPwm, dur);
  status_.last_error[0] = '\0';
  return true;
}

bool BenchActuatorTest::motorTest(const uint8_t motor, const uint8_t throttle_percent,
                                  const uint32_t duration_ms, const char* confirm,
                                  String& error) {
  if (!ensureReady(error)) return false;
  if (!confirm || strcmp(confirm, kBenchMotorConfirm) != 0) {
    error = "confirm_required";
    strlcpy(status_.last_error, "confirm_required", sizeof(status_.last_error));
    return false;
  }
  if (motor < 1 || motor > 8) {
    error = "invalid_motor";
    return false;
  }
  if (throttle_percent == 0 || throttle_percent > kBenchMotorHardMaxPercent) {
    error = "throttle_out_of_range";
    strlcpy(status_.last_error, "throttle_out_of_range", sizeof(status_.last_error));
    return false;
  }
  if (duration_ms == 0 || duration_ms > kBenchMotorMaxDurationMs) {
    error = "duration_out_of_range";
    strlcpy(status_.last_error, "duration_out_of_range", sizeof(status_.last_error));
    return false;
  }

  if (log_) log_->warn("bench", "bench_motor_requested");
  fc_->clearLastAck();
  const float timeout_s = static_cast<float>(duration_ms) / 1000.0f;
  if (!fc_->sendDoMotorTest(motor, throttle_percent, timeout_s)) {
    error = "mavlink_send_failed";
    strlcpy(status_.last_error, "mavlink_send_failed", sizeof(status_.last_error));
    return false;
  }

  strlcpy(status_.last_command, "motor_test", sizeof(status_.last_command));
  strlcpy(status_.active_test, "MOTOR", sizeof(status_.active_test));
  strlcpy(status_.last_ack_result, "sent", sizeof(status_.last_ack_result));
  motor_clear_at_ms_ = millis() + duration_ms + 500;
  status_.last_error[0] = '\0';
  return true;
}

bool BenchActuatorTest::kill(String& error) {
  refreshFc();
  if (log_) log_->warn("bench", "bench_kill");
  pending_return_ = false;
  motor_clear_at_ms_ = 0;
  strlcpy(status_.active_test, "KILL", sizeof(status_.active_test));
  strlcpy(status_.last_command, "kill", sizeof(status_.last_command));

  if (fc_ && fc_->status().connected) {
    fc_->sendDoSetServo(1, kBenchRudderTrimPwm);
    // Stop motor test with 0% short pulse if supported.
    fc_->sendDoMotorTest(1, 0, 0.1f);
  } else {
    error = "fc_not_connected_kill_local_only";
    strlcpy(status_.last_error, "fc_not_connected_kill_local_only", sizeof(status_.last_error));
  }
  return true;
}

void BenchActuatorTest::toJson(JsonDocument& doc) const {
  doc["enabled"] = status_.enabled;
  doc["fc_connected"] = status_.fc_connected;
  doc["safety_confirm_required"] = status_.safety_confirm_required;
  doc["motor_test_allowed"] = status_.motor_test_allowed;
  doc["rudder_test_allowed"] = status_.rudder_test_allowed;
  doc["last_command"] = status_.last_command;
  doc["last_ack_result"] = status_.last_ack_result;
  doc["last_error"] = status_.last_error;
  doc["active_test"] = status_.active_test;
  JsonObject limits = doc["limits"].to<JsonObject>();
  limits["motor_max_percent"] = status_.motor_max_percent;
  limits["motor_max_duration_ms"] = status_.motor_max_duration_ms;
  limits["rudder_min_pwm"] = status_.rudder_min_pwm;
  limits["rudder_max_pwm"] = status_.rudder_max_pwm;
  limits["rudder_trim_pwm"] = status_.rudder_trim_pwm;
  if (fc_ && fc_->lastAck().valid) {
    JsonObject ack = doc["last_mav_ack"].to<JsonObject>();
    ack["command"] = fc_->lastAck().command;
    ack["result"] = fc_->lastAck().result;
    ack["ok"] = fc_->lastAck().result == 0;
    if (fc_->lastAck().result != 0) {
      doc["autopilot_denied"] = true;
    }
  }
}
