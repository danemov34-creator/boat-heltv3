#include "loopback_tx_policy.h"

void LoopbackTxPolicyQueue::noteDrop(const char* reason) {
  last_drop_reason = reason ? reason : "unknown";
  if (!reason) return;
  if (strcmp(reason, "rate_limited") == 0) ++drop_rate_limited;
  else if (strcmp(reason, "loopback_queue_full") == 0 || strcmp(reason, "queue_full") == 0)
    ++drop_queue_full;
  else if (strcmp(reason, "seq_superseded") == 0) ++drop_seq_superseded;
  else if (strcmp(reason, "peer_offline") == 0) ++drop_peer_offline;
  else if (strcmp(reason, "no_route") == 0) ++drop_no_route;
}

bool LoopbackTxPolicyQueue::empty() const {
  for (size_t i = 0; i < M19_LOOPBACK_QUEUE_CAPACITY; ++i) {
    if (items_[i].active) return false;
  }
  return true;
}

size_t LoopbackTxPolicyQueue::length() const {
  size_t n = 0;
  for (size_t i = 0; i < M19_LOOPBACK_QUEUE_CAPACITY; ++i) {
    if (items_[i].active) ++n;
  }
  return n;
}

int LoopbackTxPolicyQueue::findFreeSlot() const {
  for (size_t i = 0; i < M19_LOOPBACK_QUEUE_CAPACITY; ++i) {
    if (!items_[i].active) return static_cast<int>(i);
  }
  return -1;
}

int LoopbackTxPolicyQueue::findSupersedeAxisSlot() const {
  // Prefer replacing an existing non-priority axis item (keep-latest).
  int best = -1;
  unsigned long oldest = 0;
  for (size_t i = 0; i < M19_LOOPBACK_QUEUE_CAPACITY; ++i) {
    if (!items_[i].active || items_[i].is_priority) continue;
    if (best < 0 || items_[i].queued_ms <= oldest) {
      best = static_cast<int>(i);
      oldest = items_[i].queued_ms;
    }
  }
  return best;
}

int LoopbackTxPolicyQueue::findLowestAxisSlot() const {
  return findSupersedeAxisSlot();
}

bool LoopbackTxPolicyQueue::admit(const String& line, const char* type_hint, const String& nsu_mid,
                                  const String& vehicle_id, int32_t seq, bool is_neutral,
                                  bool is_priority, String& reason_out,
                                  String* superseded_mid_out) {
  reason_out = "";
  if (superseded_mid_out) *superseded_mid_out = "";
  int slot = findFreeSlot();
  if (slot < 0) {
    if (is_priority) {
      // Drop a stale axis item to make room for neutral/estop.
      slot = findLowestAxisSlot();
      if (slot >= 0) {
        noteDrop("seq_superseded");
        if (superseded_mid_out) *superseded_mid_out = items_[slot].nsu_mid;
        items_[slot].active = false;
      }
    } else {
      // Keep-latest: replace oldest axis slot.
      slot = findSupersedeAxisSlot();
      if (slot >= 0) {
        noteDrop("seq_superseded");
        if (superseded_mid_out) *superseded_mid_out = items_[slot].nsu_mid;
        items_[slot].active = false;
      }
    }
  }
  if (slot < 0) {
    reason_out = "loopback_queue_full";
    noteDrop("loopback_queue_full");
    return false;
  }

  LoopbackQueuedItem& m = items_[slot];
  m.line = line;
  m.type_hint = type_hint ? type_hint : "";
  m.nsu_mid = nsu_mid;
  m.vehicle_id = vehicle_id;
  m.seq = seq;
  m.is_neutral = is_neutral;
  m.is_priority = is_priority || is_neutral;
  m.queued_ms = millis();
  m.active = true;
  ++admitted_count;
  return true;
}

bool LoopbackTxPolicyQueue::popReady(LoopbackQueuedItem& out) {
  int best = -1;
  // Priority first, then oldest.
  for (size_t i = 0; i < M19_LOOPBACK_QUEUE_CAPACITY; ++i) {
    if (!items_[i].active) continue;
    if (best < 0) {
      best = static_cast<int>(i);
      continue;
    }
    const LoopbackQueuedItem& a = items_[i];
    const LoopbackQueuedItem& b = items_[best];
    if (a.is_priority && !b.is_priority) {
      best = static_cast<int>(i);
    } else if (a.is_priority == b.is_priority && a.queued_ms < b.queued_ms) {
      best = static_cast<int>(i);
    }
  }
  if (best < 0) return false;
  out = items_[best];
  items_[best].active = false;
  ++routed_count;
  return true;
}
