#pragma once

#include "navbus_types.h"

class EventLog;

class NavBusLink {
 public:
  bool begin(EventLog* log);
  void update(unsigned long now_ms);
  void resetStats();
  bool ingestLine(const char* line, unsigned long now_ms);

  const NavStatus& status() const { return status_; }
  void toJson(JsonDocument& doc) const;
  void fillHeartbeatCompact(JsonObject dest) const;

 private:
  void handleMessage(const char* type, JsonObjectConst envelope, JsonObjectConst p,
                     unsigned long now_ms);
  void refreshConnected(unsigned long now_ms);

  EventLog* log_ = nullptr;
  HardwareSerial* serial_ = nullptr;
  NavStatus status_{};
  bool uart_ready_ = false;
  bool was_connected_ = false;

  static constexpr size_t kLineCap = 512;
  char line_buf_[kLineCap];
  size_t line_len_ = 0;
};
