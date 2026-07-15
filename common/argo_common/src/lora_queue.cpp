#include "lora_queue.h"

bool LoraTxQueue::enqueue(const String& line, const char* type_hint, const MsgPriority priority,
                           const bool requires_ack, const String& mid) {
  if (count_ >= kLoraQueueCapacity) {
    dropLowest();
    ++queue_overflow_count;
    last_dropped_reason = "queue full";
  }
  if (count_ >= kLoraQueueCapacity) return false;

  QueuedLoraMessage& m = items_[count_++];
  m.line = line;
  m.type_hint = type_hint ? type_hint : "";
  m.mid = mid;
  m.priority = priority;
  m.requires_ack = requires_ack;
  m.retries_left = requires_ack ? kMaxAckRetries : 0;
  m.queued_ms = millis();
  ++queued_count;
  return true;
}

void LoraTxQueue::dropLowest() {
  if (count_ == 0) return;
  size_t drop_idx = 0;
  MsgPriority worst = items_[0].priority;
  for (size_t i = 1; i < count_; ++i) {
    if (static_cast<uint8_t>(items_[i].priority) > static_cast<uint8_t>(worst)) {
      worst = items_[i].priority;
      drop_idx = i;
    }
  }
  if (worst == MsgPriority::PRIORITY_CRITICAL) return;
  ++dropped_by_priority[static_cast<uint8_t>(worst)];
  for (size_t i = drop_idx; i + 1 < count_; ++i) items_[i] = items_[i + 1];
  --count_;
}

bool LoraTxQueue::pop(QueuedLoraMessage& out) {
  if (count_ == 0) return false;
  size_t best = 0;
  for (size_t i = 1; i < count_; ++i) {
    if (static_cast<uint8_t>(items_[i].priority) < static_cast<uint8_t>(items_[best].priority)) {
      best = i;
    }
  }
  out = items_[best];
  for (size_t i = best; i + 1 < count_; ++i) items_[i] = items_[i + 1];
  --count_;
  return true;
}

void LoraTxQueue::resetStats() {
  queued_count = 0;
  queue_overflow_count = 0;
  tx_rate_limit_count = 0;
  last_dropped_reason = "";
  for (int i = 0; i < 4; ++i) {
    sent_by_priority[i] = 0;
    dropped_by_priority[i] = 0;
  }
}
