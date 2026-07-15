#include "ack_manager.h"

bool AckManager::registerPending(const String& mid, const String& line, const char* type_hint,
                                  const MsgPriority priority) {
  pending_.mid = mid;
  pending_.line = line;
  pending_.type_hint = type_hint ? type_hint : "";
  pending_.priority = priority;
  pending_.retries_left = kMaxAckRetries;
  pending_.sent_ms = millis();
  pending_.active = true;
  ++ack_required_sent;
  return true;
}

bool AckManager::onAck(const char* ack_mid, const bool ok, PendingAck& retry_out) {
  if (!pending_.active || !ack_mid) return false;
  if (pending_.mid != ack_mid) return false;
  if (!ok) return false;
  ++ack_received;
  pending_.active = false;
  return true;
}

void AckManager::checkTimeouts(const unsigned long now_ms, PendingAck& retry_out) {
  if (!pending_.active) return;
  if (now_ms - pending_.sent_ms < kAckTimeoutMs) return;
  ++ack_timeout;
  if (pending_.retries_left > 0) {
    --pending_.retries_left;
    ++retry_count;
    retry_out = pending_;
    pending_.sent_ms = now_ms;
    return;
  }
  ++failed_after_retries;
  pending_.active = false;
}

void AckManager::clearPending() { pending_.active = false; }

void AckManager::toJson(JsonDocument& doc) const {
  doc["ack_required_sent"] = ack_required_sent;
  doc["ack_received"] = ack_received;
  doc["ack_timeout"] = ack_timeout;
  doc["retry_count"] = retry_count;
  doc["failed_after_retries"] = failed_after_retries;
  doc["duplicate_ack_count"] = duplicate_ack_count;
  doc["pending_ack"] = pending_.active ? pending_.mid : "";
}
