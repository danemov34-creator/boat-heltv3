#include "aj_sr04m_sensor.h"

#include "sensor_config.h"

#include <math.h>
#include <string.h>

namespace {

constexpr unsigned long kPingIntervalMs = 120;
constexpr unsigned long kEchoTimeoutUs = 60000;

}  // namespace

void AjSr04mSensor::setStatus(const char* status, const bool ok) {
  strlcpy(status_.status, status, sizeof(status_.status));
  status_.ok = ok;
}

void AjSr04mSensor::applyPins(const int8_t trig, const int8_t echo) {
  trig_pin_ = trig;
  echo_pin_ = echo;
  pinMode(trig_pin_, OUTPUT);
  digitalWrite(trig_pin_, LOW);
  // Pulldown so a disconnected Echo reads LOW, not floating HIGH.
  pinMode(echo_pin_, INPUT_PULLDOWN);
  status_.trig_pin = trig_pin_;
  status_.echo_pin = echo_pin_;
}

bool AjSr04mSensor::begin() {
#if !ESP32_DEPTH_ENABLED
  setStatus("disabled", false);
  return false;
#else
  filter_.reset();
  status_ = DepthStatus{};
  status_.present = true;
  applyPins(ESP32_DEPTH_TRIG_PIN, ESP32_DEPTH_ECHO_PIN);
  setStatus("ready", false);
  return true;
#endif
}

bool AjSr04mSensor::pingOnce(const int8_t trig, const int8_t echo, float& raw_cm,
                              uint8_t& echo_idle) {
  pinMode(trig, OUTPUT);
  pinMode(echo, INPUT_PULLDOWN);
  digitalWrite(trig, LOW);
  delayMicroseconds(5);
  echo_idle = static_cast<uint8_t>(digitalRead(echo));

  digitalWrite(trig, HIGH);
  delayMicroseconds(20);
  digitalWrite(trig, LOW);

  const unsigned long duration_us = pulseIn(echo, HIGH, kEchoTimeoutUs);
  if (duration_us == 0) return false;
  raw_cm = static_cast<float>(duration_us) / 58.0f;
  return true;
}

bool AjSr04mSensor::readRawCm(float& raw_cm) {
#if !ESP32_DEPTH_ENABLED
  (void)raw_cm;
  return false;
#else
  // Fixed mapping: Trig=GPIO18, Echo=GPIO19 (no auto-swap).
  applyPins(ESP32_DEPTH_TRIG_PIN, ESP32_DEPTH_ECHO_PIN);

  status_.gpio18_idle = static_cast<uint8_t>(digitalRead(18));
  status_.gpio19_idle = static_cast<uint8_t>(digitalRead(19));

  uint8_t idle = 0;
  if (!pingOnce(trig_pin_, echo_pin_, raw_cm, idle)) {
    status_.echo_idle = idle;
    status_.gpio18_idle = static_cast<uint8_t>(digitalRead(18));
    status_.gpio19_idle = static_cast<uint8_t>(digitalRead(19));
    return false;
  }
  status_.echo_idle = idle;
  return true;
#endif
}

bool AjSr04mSensor::read(const unsigned long now_ms) {
#if !ESP32_DEPTH_ENABLED
  (void)now_ms;
  return false;
#else
  if (now_ms - last_ping_ms_ < kPingIntervalMs) {
    if (status_.last_read_ms > 0) {
      status_.age_ms = now_ms - status_.last_read_ms;
    }
    return status_.ok;
  }
  last_ping_ms_ = now_ms;

  float raw_cm = 0.0f;
  if (!readRawCm(raw_cm)) {
    ++status_.read_errors;
    setStatus("no_echo", false);
    if (status_.last_read_ms > 0) {
      status_.age_ms = now_ms - status_.last_read_ms;
    }
    return false;
  }

  ++status_.samples;
  status_.raw_cm = raw_cm;
  status_.rejected = filter_.rejectedCount();

  const float filtered_cm = filter_.push(raw_cm);
  if (isnan(filtered_cm)) {
    setStatus("filtering", false);
    return false;
  }

  status_.filtered_cm = filtered_cm;
  status_.depth_m = filtered_cm / 100.0f;
  status_.last_read_ms = now_ms;
  status_.age_ms = 0;
  status_.has_reading = true;
  setStatus("ok", true);
  return true;
#endif
}

void AjSr04mSensor::resetStats() {
  status_.samples = 0;
  status_.read_errors = 0;
  filter_.reset();
  status_.rejected = 0;
}
