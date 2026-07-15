#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "protocol_constants.h"

struct PendingAck {
  String mid;
  String type_hint;
  String line;
  MsgPriority priority = MsgPriority::PRIORITY_NORMAL;
  uint8_t retries_left = 0;
  unsigned long sent_ms = 0;
  bool active = false;
};

class AckManager {
 public:
  uint32_t ack_required_sent = 0;
  uint32_t ack_received = 0;
  uint32_t ack_timeout = 0;
  uint32_t retry_count = 0;
  uint32_t failed_after_retries = 0;
  uint32_t duplicate_ack_count = 0;

  bool registerPending(const String& mid, const String& line, const char* type_hint,
                       MsgPriority priority);
  bool onAck(const char* ack_mid, bool ok, PendingAck& retry_out);
  void checkTimeouts(unsigned long now_ms, PendingAck& retry_out);
  bool hasPending() const { return pending_.active; }
  void clearPending();
  void toJson(JsonDocument& doc) const;

 private:
  PendingAck pending_;
};
