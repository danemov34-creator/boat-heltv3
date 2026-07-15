#include "link_history.h"

void LinkHistory::addSample(const LinkHistorySample& sample) {
  samples_[head_] = sample;
  head_ = (head_ + 1) % kLinkHistorySize;
  if (count_ < kLinkHistorySize) ++count_;
}

void LinkHistory::reset() {
  count_ = 0;
  head_ = 0;
}

void LinkHistory::getStats(int& rssi_min, int& rssi_max, int& rssi_avg, float& snr_min,
                            float& snr_max, float& snr_avg, int& health_min, int& health_max,
                            int& health_avg) const {
  if (count_ == 0) {
    rssi_min = rssi_max = rssi_avg = 0;
    snr_min = snr_max = snr_avg = 0;
    health_min = health_max = health_avg = 0;
    return;
  }
  rssi_min = 999;
  rssi_max = -999;
  snr_min = 99.0f;
  snr_max = -99.0f;
  health_min = 999;
  health_max = -999;
  long rssi_sum = 0;
  float snr_sum = 0;
  long health_sum = 0;
  for (size_t i = 0; i < count_; ++i) {
    const LinkHistorySample& s = samples_[i];
    if (s.rssi < rssi_min) rssi_min = s.rssi;
    if (s.rssi > rssi_max) rssi_max = s.rssi;
    if (s.snr < snr_min) snr_min = s.snr;
    if (s.snr > snr_max) snr_max = s.snr;
    if (s.link_health_score < health_min) health_min = s.link_health_score;
    if (s.link_health_score > health_max) health_max = s.link_health_score;
    rssi_sum += s.rssi;
    snr_sum += s.snr;
    health_sum += s.link_health_score;
  }
  rssi_avg = static_cast<int>(rssi_sum / static_cast<long>(count_));
  snr_avg = snr_sum / static_cast<float>(count_);
  health_avg = static_cast<int>(health_sum / static_cast<long>(count_));
}

void LinkHistory::toJson(JsonDocument& doc) const {
  JsonArray arr = doc["samples"].to<JsonArray>();
  for (size_t i = 0; i < count_; ++i) {
    const LinkHistorySample& s = samples_[i];
    JsonObject o = arr.add<JsonObject>();
    o["timestamp_ms"] = s.timestamp_ms;
    o["rssi"] = s.rssi;
    o["snr"] = s.snr;
    o["packet_loss_percent"] = s.packet_loss_percent;
    o["link_health_score"] = s.link_health_score;
    o["rx_count"] = s.rx_count;
    o["tx_count"] = s.tx_count;
    o["last_seen_age_ms"] = s.last_seen_age_ms;
  }
  int rmin, rmax, ravg, hmin, hmax, havg;
  float smin, smax, savg;
  getStats(rmin, rmax, ravg, smin, smax, savg, hmin, hmax, havg);
  doc["stats"]["rssi_min"] = rmin;
  doc["stats"]["rssi_max"] = rmax;
  doc["stats"]["rssi_avg"] = ravg;
  doc["stats"]["snr_min"] = smin;
  doc["stats"]["snr_max"] = smax;
  doc["stats"]["snr_avg"] = savg;
  doc["stats"]["health_min"] = hmin;
  doc["stats"]["health_max"] = hmax;
  doc["stats"]["health_avg"] = havg;
  doc["count"] = count_;
}
