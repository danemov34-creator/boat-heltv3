#include "pico2_sensor_link.h"

#include "event_log.h"
#include "pico2_sensor_config.h"

#include <ArduinoJson.h>
#include <string.h>

bool Pico2SensorLink::begin(EventLog* log) {
  log_ = log;
  status_ = Pico2SensorNodeStatus{};
  markNotSeen(millis());

#if !ARGO_PICO2_SENSOR_ENABLED
  return false;
#else
  if (kPico2UartNum < 0 || kPico2UartNum > 2) return false;
  serial_ = new HardwareSerial(kPico2UartNum);
  serial_->begin(kPico2UartBaud, SERIAL_8N1, kPico2UartRxPin, kPico2UartTxPin);
  uart_ready_ = true;
  if (log_) log_->info("pico2", "pico2_uart_begin_ok");
  return true;
#endif
}

void Pico2SensorLink::markNotSeen(const unsigned long now_ms) {
  status_.seen = false;
  status_.magnetometer = CmdMagnetometerStatus{};
  strlcpy(status_.magnetometer.status, "pico2_not_seen", sizeof(status_.magnetometer.status));
  status_.last_update_ms = now_ms;
}

unsigned long Pico2SensorLink::lastSeenAgeMs(const unsigned long now_ms) const {
  if (!status_.seen || status_.last_seen_ms == 0) return 0;
  return now_ms - status_.last_seen_ms;
}

bool Pico2SensorLink::isSeen(const unsigned long now_ms) const {
  return status_.seen && status_.last_seen_ms > 0 &&
         (now_ms - status_.last_seen_ms) <= kPico2NotSeenTimeoutMs;
}

void Pico2SensorLink::parseMagnetometer(const JsonObjectConst mag, const unsigned long now_ms) {
  CmdMagnetometerStatus& m = status_.magnetometer;
  m.present = mag["present"] | false;
  m.ok = mag["ok"] | false;
  const char* st = mag["status"] | "pico2_not_seen";
  strlcpy(m.status, st, sizeof(m.status));
  m.calibrated = mag["calibrated"] | false;
  const char* cs = mag["calibration_state"] | "uncalibrated";
  strlcpy(m.calibration_state, cs, sizeof(m.calibration_state));
  m.samples = mag["samples"] | 0;
  m.read_errors = mag["read_errors"] | 0;
  m.saturated = mag["saturated"] | false;
  m.age_ms = mag["age_ms"] | 0;
  m.used_for_heading = false;
  m.used_for_control = false;
  const char* addr = mag["address"] | "";
  strlcpy(m.address, addr, sizeof(m.address));
  m.has_reading = !mag["x_uT"].isNull();
  if (m.has_reading) {
    m.x_uT = mag["x_uT"] | 0.0f;
    m.y_uT = mag["y_uT"] | 0.0f;
    m.z_uT = mag["z_uT"] | 0.0f;
    m.magnitude_uT = mag["magnitude_uT"] | 0.0f;
    m.temperature_c = mag["temperature_c"] | 0.0f;
  }
  status_.last_update_ms = now_ms;
}

bool Pico2SensorLink::parseSensorStatus(const JsonObjectConst p, const unsigned long now_ms) {
  const char* node_id = p["node_id"] | "";
  if (node_id[0]) strlcpy(status_.node_id, node_id, sizeof(status_.node_id));
  JsonObjectConst sensors = p["sensors"];
  if (sensors.isNull()) return false;
  JsonObjectConst mag = sensors["magnetometer"];
  if (mag.isNull()) return false;
  status_.seen = true;
  status_.last_seen_ms = now_ms;
  parseMagnetometer(mag, now_ms);
  return true;
}

bool Pico2SensorLink::ingestLine(const char* line, const unsigned long now_ms) {
  if (!line || line[0] != '{') return false;
  JsonDocument doc;
  if (deserializeJson(doc, line)) return false;
  const char* type = doc["t"] | "";
  if (strcmp(type, "pico_sensor_status") != 0) return false;
  JsonObjectConst p = doc["p"];
  if (p.isNull()) return false;
  return parseSensorStatus(p, now_ms);
}

void Pico2SensorLink::update(const unsigned long now_ms) {
#if !ARGO_PICO2_SENSOR_ENABLED
  (void)now_ms;
  return;
#else
  if (!uart_ready_ || !serial_) return;

  while (serial_->available() > 0) {
    const char c = static_cast<char>(serial_->read());
    if (c == '\n' || c == '\r') {
      if (line_len_ > 0) {
        line_buf_[line_len_] = '\0';
        ingestLine(line_buf_, now_ms);
        line_len_ = 0;
      }
      continue;
    }
    if (line_len_ + 1 < kLineCap) {
      line_buf_[line_len_++] = c;
    }
  }

  if (status_.seen && !isSeen(now_ms)) {
    markNotSeen(now_ms);
  }
#endif
}
