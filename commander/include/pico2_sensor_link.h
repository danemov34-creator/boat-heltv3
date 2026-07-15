#pragma once

#include "pico2_sensor_types.h"

class EventLog;

class Pico2SensorLink {
 public:
  bool begin(EventLog* log);
  void update(unsigned long now_ms);
  bool ingestLine(const char* line, unsigned long now_ms);

  const Pico2SensorNodeStatus& status() const { return status_; }
  unsigned long lastSeenAgeMs(unsigned long now_ms) const;
  bool isSeen(unsigned long now_ms) const;

 private:
  bool parseSensorStatus(JsonObjectConst p, unsigned long now_ms);
  void parseMagnetometer(JsonObjectConst mag, unsigned long now_ms);
  void markNotSeen(unsigned long now_ms);

  EventLog* log_ = nullptr;
  HardwareSerial* serial_ = nullptr;
  Pico2SensorNodeStatus status_{};
  bool uart_ready_ = false;

  static constexpr size_t kLineCap = 512;
  char line_buf_[kLineCap];
  size_t line_len_ = 0;
};
