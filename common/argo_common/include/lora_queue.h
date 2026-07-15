#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "protocol_constants.h"

struct QueuedLoraMessage {
  String line;
  String type_hint;
  String mid;
  MsgPriority priority = MsgPriority::PRIORITY_NORMAL;
  bool requires_ack = false;
  uint8_t retries_left = 0;
  unsigned long queued_ms = 0;
};

class LoraTxQueue {
 public:
  uint32_t queued_count = 0;
  uint32_t sent_by_priority[4] = {0, 0, 0, 0};
  uint32_t dropped_by_priority[4] = {0, 0, 0, 0};
  uint32_t queue_overflow_count = 0;
  uint32_t tx_rate_limit_count = 0;
  String last_dropped_reason;
  unsigned long last_rate_limit_ms = 0;

  bool enqueue(const String& line, const char* type_hint, MsgPriority priority, bool requires_ack,
               const String& mid);
  bool pop(QueuedLoraMessage& out);
  bool empty() const { return count_ == 0; }
  size_t length() const { return count_; }
  void resetStats();

 private:
  QueuedLoraMessage items_[kLoraQueueCapacity];
  size_t count_ = 0;

  void dropLowest();
};
