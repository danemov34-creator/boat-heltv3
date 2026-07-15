#pragma once

#include <Arduino.h>

struct NsuPendingPing {
  bool active = false;
  String nsu_mid;
  String radio_mid;
  String vehicle_id;
  String link;
  String lora_line;
  unsigned long queued_ms = 0;
  unsigned long sent_ms = 0;
  unsigned long last_tx_ms = 0;
  unsigned long timeout_ms = 0;
  uint8_t tx_count = 0;
};

class NsuPingCorrelator {
 public:
  static constexpr size_t kMaxPending = 4;

  void reset();
  bool registerPending(const String& nsu_mid, const String& radio_mid, const String& vehicle_id,
                       const String& link, const String& lora_line, unsigned long timeout_ms);
  void noteTransmitted(NsuPendingPing* slot, unsigned long tx_ms);
  bool refreshRetryMid(NsuPendingPing* slot, String& line_out);
  NsuPendingPing* findByRadioMid(const char* radio_mid);
  NsuPendingPing* findByNsuMid(const char* nsu_mid);
  void clear(NsuPendingPing* slot);
  size_t activeCount() const;
  NsuPendingPing* begin() { return slots_; }
  const NsuPendingPing* begin() const { return slots_; }
  NsuPendingPing* end() { return slots_ + kMaxPending; }
  const NsuPendingPing* end() const { return slots_ + kMaxPending; }

 private:
  NsuPendingPing slots_[kMaxPending];
  NsuPendingPing* allocSlot();
};
