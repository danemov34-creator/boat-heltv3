#include "event_log.h"

void EventLog::begin(const size_t max_entries) {
  (void)max_entries;
  count_ = 0;
  head_ = 0;
}

void EventLog::append(const char* level, const char* source, const char* message) {
  Entry& e = entries_[head_];
  e.ts_ms = millis();
  e.level = level;
  e.source = source;
  e.message = message;
  head_ = (head_ + 1) % kMaxStored;
  if (count_ < kMaxStored) ++count_;
}

void EventLog::info(const char* source, const char* message) { append("info", source, message); }
void EventLog::warn(const char* source, const char* message) { append("warn", source, message); }
void EventLog::error(const char* source, const char* message) { append("error", source, message); }
void EventLog::operatorAction(const char* source, const char* message) {
  append("operator", source, message);
}

void EventLog::getJson(JsonDocument& doc) const {
  JsonArray arr = doc["entries"].to<JsonArray>();
  if (count_ == 0) return;
  const size_t start = (head_ + kMaxStored - count_) % kMaxStored;
  for (size_t i = 0; i < count_; ++i) {
    const Entry& e = entries_[(start + i) % kMaxStored];
    JsonObject row = arr.add<JsonObject>();
    row["timestamp_ms"] = e.ts_ms;
    row["level"] = e.level;
    row["source"] = e.source;
    row["message"] = e.message;
  }
}
