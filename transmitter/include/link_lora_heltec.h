#pragma once

#include "link_driver.h"

class EventLog;
class LoraJsonLink;
struct ProtocolState;

class LinkLoraHeltecDriver : public LinkDriver {
 public:
  using SendFn = bool (*)(void* ctx, const String& line, const char* type_hint, String& err);

  LinkLoraHeltecDriver() = default;
  void bind(LoraJsonLink* lora, ProtocolState* protocol, EventLog* log, void* ctx, SendFn send_fn);

  const char* name() const override { return "lora_heltec"; }
  const char* transport() const override { return "sx1262_lora"; }
  bool begin() override;
  void update() override;
  bool isAvailable() const override;
  LinkCapabilities capabilities() const override;
  void refreshMetrics(LinkMetrics& out) const override;
  bool sendLine(const String& line, const char* type_hint, String& error_out) override;
  bool applyConfig(const JsonObjectConst& cfg, JsonObject& applied, String& error_out) override;
  void resetStats() override;
  void noteRx(int rssi, float snr) override;
  void notePingRtt(unsigned long rtt_ms) override;

 private:
  LoraJsonLink* lora_ = nullptr;
  ProtocolState* protocol_ = nullptr;
  EventLog* log_ = nullptr;
  void* ctx_ = nullptr;
  SendFn send_fn_ = nullptr;
  int8_t tx_power_dbm_ = 14;
  int rssi_min_ = 0;
  int rssi_max_ = -999;
  float snr_min_ = 99.0f;
  float snr_max_ = -99.0f;
  unsigned long last_seen_ms_ = 0;
  unsigned long rtt_last_ms_ = 0;
  unsigned long rtt_sum_ms_ = 0;
  uint32_t rtt_samples_ = 0;
  uint32_t parse_errors_ = 0;
  uint32_t oversized_drops_ = 0;
  uint32_t error_count_ = 0;
};
