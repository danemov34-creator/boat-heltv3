#include "nsu_ping_correlator.h"

#include <ArduinoJson.h>

void NsuPingCorrelator::reset() {
  for (size_t i = 0; i < kMaxPending; ++i) slots_[i] = NsuPendingPing{};
}

NsuPendingPing* NsuPingCorrelator::allocSlot() {
  for (size_t i = 0; i < kMaxPending; ++i) {
    if (!slots_[i].active) return &slots_[i];
  }
  return nullptr;
}

bool NsuPingCorrelator::registerPending(const String& nsu_mid, const String& radio_mid,
                                         const String& vehicle_id, const String& link,
                                         const String& lora_line, const unsigned long timeout_ms) {
  if (nsu_mid.length() == 0 || radio_mid.length() == 0 || lora_line.length() == 0) return false;
  NsuPendingPing* existing = findByNsuMid(nsu_mid.c_str());
  if (!existing) existing = allocSlot();
  if (!existing) {
    NsuPendingPing* oldest = nullptr;
    for (size_t i = 0; i < kMaxPending; ++i) {
      if (!slots_[i].active) continue;
      if (!oldest || slots_[i].sent_ms < oldest->sent_ms) oldest = &slots_[i];
    }
    if (oldest) {
      *oldest = NsuPendingPing{};
      existing = oldest;
    }
  }
  if (!existing) return false;
  existing->active = true;
  existing->nsu_mid = nsu_mid;
  existing->radio_mid = radio_mid;
  existing->vehicle_id = vehicle_id;
  existing->link = link;
  existing->lora_line = lora_line;
  existing->queued_ms = millis();
  existing->sent_ms = 0;
  existing->last_tx_ms = 0;
  existing->timeout_ms = timeout_ms;
  existing->tx_count = 0;
  return true;
}

void NsuPingCorrelator::noteTransmitted(NsuPendingPing* slot, const unsigned long tx_ms) {
  if (!slot || !slot->active) return;
  if (slot->sent_ms == 0) slot->sent_ms = tx_ms;
  slot->last_tx_ms = tx_ms;
}

bool NsuPingCorrelator::refreshRetryMid(NsuPendingPing* slot, String& line_out) {
  if (!slot || !slot->active || slot->lora_line.length() == 0) return false;
  JsonDocument doc;
  if (deserializeJson(doc, slot->lora_line)) return false;
  const String new_radio_mid = String("tx-ping-") + String(millis());
  doc["mid"] = new_radio_mid;
  doc["ts"] = millis();
  slot->radio_mid = new_radio_mid;
  line_out = "";
  if (serializeJson(doc, line_out) == 0) return false;
  slot->lora_line = line_out;
  return true;
}

NsuPendingPing* NsuPingCorrelator::findByRadioMid(const char* radio_mid) {
  if (!radio_mid || !radio_mid[0]) return nullptr;
  for (size_t i = 0; i < kMaxPending; ++i) {
    if (slots_[i].active && slots_[i].radio_mid == radio_mid) return &slots_[i];
  }
  return nullptr;
}

NsuPendingPing* NsuPingCorrelator::findByNsuMid(const char* nsu_mid) {
  if (!nsu_mid || !nsu_mid[0]) return nullptr;
  for (size_t i = 0; i < kMaxPending; ++i) {
    if (slots_[i].active && slots_[i].nsu_mid == nsu_mid) return &slots_[i];
  }
  return nullptr;
}

void NsuPingCorrelator::clear(NsuPendingPing* slot) {
  if (!slot) return;
  *slot = NsuPendingPing{};
}

size_t NsuPingCorrelator::activeCount() const {
  size_t n = 0;
  for (size_t i = 0; i < kMaxPending; ++i) {
    if (slots_[i].active) ++n;
  }
  return n;
}
