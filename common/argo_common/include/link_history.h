#pragma once

#include <ArduinoJson.h>

#include "protocol_constants.h"

struct LinkHistorySample {
  unsigned long timestamp_ms = 0;
  int rssi = 0;
  float snr = 0.0f;
  float packet_loss_percent = 0.0f;
  int link_health_score = 0;
  uint32_t rx_count = 0;
  uint32_t tx_count = 0;
  unsigned long last_seen_age_ms = 0;
};

class LinkHistory {
 public:
  void addSample(const LinkHistorySample& sample);
  void toJson(JsonDocument& doc) const;
  void getStats(int& rssi_min, int& rssi_max, int& rssi_avg, float& snr_min, float& snr_max,
                float& snr_avg, int& health_min, int& health_max, int& health_avg) const;
  void reset();

 private:
  LinkHistorySample samples_[kLinkHistorySize];
  size_t count_ = 0;
  size_t head_ = 0;
};
