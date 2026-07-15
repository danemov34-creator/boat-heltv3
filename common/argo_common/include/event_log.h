#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

class EventLog {
 public:
  void begin(size_t max_entries = 40);
  void info(const char* source, const char* message);
  void warn(const char* source, const char* message);
  void error(const char* source, const char* message);
  void operatorAction(const char* source, const char* message);
  void getJson(JsonDocument& doc) const;

 private:
  struct Entry {
    unsigned long ts_ms = 0;
    String level;
    String source;
    String message;
  };

  static constexpr size_t kMaxStored = 40;
  Entry entries_[kMaxStored];
  size_t count_ = 0;
  size_t head_ = 0;

  void append(const char* level, const char* source, const char* message);
};
