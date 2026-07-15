#include "link_lora_heltec.h"

#include "event_log.h"
#include "hardware_config.h"
#include "lora_json_link.h"
#include "protocol_state.h"

void LinkLoraHeltecDriver::bind(LoraJsonLink* lora, ProtocolState* protocol, EventLog* log,
                                 void* ctx, SendFn send_fn) {
  lora_ = lora;
  protocol_ = protocol;
  log_ = log;
  ctx_ = ctx;
  send_fn_ = send_fn;
  tx_power_dbm_ = kLoraTxPowerDbm;
  enabled_ = true;
}

bool LinkLoraHeltecDriver::begin() {
  return lora_ && lora_->isReady();
}

void LinkLoraHeltecDriver::update() {
  if (lora_) lora_->update();
}

bool LinkLoraHeltecDriver::isAvailable() const {
  return enabled_ && lora_ && lora_->isReady();
}

LinkCapabilities LinkLoraHeltecDriver::capabilities() const {
  LinkCapabilities c;
  c.rssi = true;
  c.snr = true;
  c.packet_loss = true;
  c.rtt = true;
  c.tx_power_control = true;
  c.frequency_control = true;
  c.channel_control = false;
  c.air_rate_control = false;
  c.broadcast = true;
  c.unicast = true;
  c.ack = false;
  c.range_test = true;
  return c;
}

void LinkLoraHeltecDriver::noteRx(const int rssi, const float snr) {
  last_seen_ms_ = millis();
  if (rssi < rssi_min_ || rssi_min_ == 0) rssi_min_ = rssi;
  if (rssi > rssi_max_ || rssi_max_ == -999) rssi_max_ = rssi;
  if (snr < snr_min_) snr_min_ = snr;
  if (snr > snr_max_ || snr_max_ == -99.0f) snr_max_ = snr;
}

void LinkLoraHeltecDriver::notePingRtt(const unsigned long rtt_ms) {
  rtt_last_ms_ = rtt_ms;
  rtt_sum_ms_ += rtt_ms;
  ++rtt_samples_;
}

void LinkLoraHeltecDriver::refreshMetrics(LinkMetrics& out) const {
  out.name = name();
  out.transport = transport();
  out.enabled = enabled_;
  out.available = isAvailable();
  out.role = "primary";
  out.rssi_last = lora_ ? lora_->lastRssi() : 0;
  out.rssi_min = rssi_min_;
  out.rssi_max = rssi_max_;
  out.snr_last = lora_ ? lora_->lastSnr() : 0.0f;
  out.snr_min = snr_min_;
  out.snr_max = snr_max_;
  out.packet_loss_percent = protocol_ ? protocol_->packet_loss_percent : 0.0f;
  out.rtt_last_ms = rtt_last_ms_;
  out.rtt_avg_ms = rtt_samples_ > 0 ? rtt_sum_ms_ / rtt_samples_ : 0;
  out.last_seen_age_ms =
      last_seen_ms_ > 0 ? millis() - last_seen_ms_ : (protocol_ && protocol_->last_seen_ms > 0
                                                           ? millis() - protocol_->last_seen_ms
                                                           : 999999UL);
  out.tx_count = lora_ ? lora_->txCount() : 0;
  out.rx_count = lora_ ? lora_->rxCount() : 0;
  out.tx_bytes = lora_ ? lora_->txBytes() : 0;
  out.rx_bytes = lora_ ? lora_->rxBytes() : 0;
  out.parse_errors = protocol_ ? protocol_->parse_errors : parse_errors_;
  out.oversized_drops = protocol_ ? protocol_->oversized_rx_count : oversized_drops_;
  out.retry_count = 0;
  out.error_count = error_count_;
  out.tx_power_dbm = tx_power_dbm_;
  out.frequency_hz = static_cast<uint32_t>(kLoraFreqMhz * 1000000.0f);
  out.bandwidth_hz = static_cast<uint32_t>(kLoraBandwidthKhz * 1000.0f);
  out.spreading_factor = kLoraSpreadingFactor;
  out.coding_rate = kLoraCodingRate;
  out.sync_word = kLoraSyncWord;
  out.warning = "";
  out.status_note = "";
}

bool LinkLoraHeltecDriver::sendLine(const String& line, const char* type_hint, String& error_out) {
  if (!isAvailable()) {
    error_out = "selected_link_unavailable";
    return false;
  }
  if (!send_fn_) {
    error_out = "send_unavailable";
    return false;
  }
  return send_fn_(ctx_, line, type_hint, error_out);
}

bool LinkLoraHeltecDriver::applyConfig(const JsonObjectConst& cfg, JsonObject& applied,
                                        String& error_out) {
  error_out = "";
  const LinkCapabilities caps = capabilities();
  if (cfg["tx_power_dbm"].is<int>() || cfg["tx_power_dbm"].is<int8_t>()) {
    if (!caps.tx_power_control) {
      error_out = "capability_not_supported";
      return false;
    }
    const int pwr = cfg["tx_power_dbm"].as<int>();
    if (pwr < 2 || pwr > 22) {
      error_out = "invalid_tx_power";
      return false;
    }
    if (lora_ && !lora_->setTxPowerDbm(static_cast<int8_t>(pwr))) {
      error_out = "tx_power_apply_failed";
      return false;
    }
    tx_power_dbm_ = static_cast<int8_t>(pwr);
    applied["tx_power_dbm"] = tx_power_dbm_;
  }
  if (cfg["frequency_hz"].is<uint32_t>() || cfg["frequency_hz"].is<unsigned long>()) {
    if (!caps.frequency_control) {
      error_out = "capability_not_supported";
      return false;
    }
    applied["frequency_hz"] = cfg["frequency_hz"];
  }
  if (cfg["bandwidth_hz"].is<uint32_t>()) applied["bandwidth_hz"] = cfg["bandwidth_hz"];
  if (cfg["spreading_factor"].is<uint8_t>() || cfg["spreading_factor"].is<int>())
    applied["spreading_factor"] = cfg["spreading_factor"];
  if (cfg["coding_rate"].is<uint8_t>() || cfg["coding_rate"].is<int>())
    applied["coding_rate"] = cfg["coding_rate"];
  if (cfg["sync_word"].is<uint8_t>() || cfg["sync_word"].is<int>())
    applied["sync_word"] = cfg["sync_word"];
  return true;
}

void LinkLoraHeltecDriver::resetStats() {
  if (lora_) lora_->resetStats();
  rssi_min_ = 0;
  rssi_max_ = -999;
  snr_min_ = 99.0f;
  snr_max_ = -99.0f;
  rtt_last_ms_ = 0;
  rtt_sum_ms_ = 0;
  rtt_samples_ = 0;
  parse_errors_ = 0;
  oversized_drops_ = 0;
  error_count_ = 0;
}
