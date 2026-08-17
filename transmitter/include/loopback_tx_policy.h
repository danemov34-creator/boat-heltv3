#pragma once

#include <Arduino.h>

#include "m19_loopback.h"
#include "protocol_constants.h"

// Dedicated M19 loopback TX policy:
// - keep latest axis-like intents
// - always preserve neutral / E-STOP-like
// - never silent-drop (caller must emit reject reason)

#ifndef M19_LOOPBACK_QUEUE_CAPACITY
#define M19_LOOPBACK_QUEUE_CAPACITY 4
#endif

struct LoopbackQueuedItem {
  String line;
  String type_hint;
  String nsu_mid;
  String vehicle_id;
  int32_t seq = 0;
  bool is_neutral = false;
  bool is_priority = false;  // neutral / estop-like
  unsigned long queued_ms = 0;
  bool active = false;
};

class LoopbackTxPolicyQueue {
 public:
  uint32_t admitted_count = 0;
  uint32_t routed_count = 0;
  uint32_t drop_rate_limited = 0;
  uint32_t drop_queue_full = 0;
  uint32_t drop_seq_superseded = 0;
  uint32_t drop_peer_offline = 0;
  uint32_t drop_no_route = 0;
  String last_drop_reason;

  // Admit a compact LoRa line. On false, reason_out is set (never silent).
  // If an older axis item is superseded, superseded_mid_out is set for explicit reject.
  bool admit(const String& line, const char* type_hint, const String& nsu_mid,
             const String& vehicle_id, int32_t seq, bool is_neutral, bool is_priority,
             String& reason_out, String* superseded_mid_out = nullptr);

  bool popReady(LoopbackQueuedItem& out);
  bool empty() const;
  size_t length() const;
  void noteDrop(const char* reason);

 private:
  LoopbackQueuedItem items_[M19_LOOPBACK_QUEUE_CAPACITY];

  int findSupersedeAxisSlot() const;
  int findFreeSlot() const;
  int findLowestAxisSlot() const;
};
