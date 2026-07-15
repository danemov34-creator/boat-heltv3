#include "protocol_state.h"

void ProtocolState::onTx(const char* type, const size_t bytes) {
  ++tx_count;
  tx_bytes += static_cast<uint32_t>(bytes);
  last_tx_type = type ? type : "";
  last_tx_ms = millis();
}

void ProtocolState::onRx(const char* type, const size_t bytes, const int rssi, const float snr) {
  ++rx_count;
  rx_bytes += static_cast<uint32_t>(bytes);
  last_rx_type = type ? type : "";
  last_rx_ms = millis();
  last_seen_ms = last_rx_ms;
  rssi_last = rssi;
  snr_last = snr;
  if (rx_count == 1 || rssi < rssi_min) rssi_min = rssi;
  if (rx_count == 1 || rssi > rssi_max) rssi_max = rssi;
  if (rx_count == 1 || snr < snr_min) snr_min = snr;
  if (rx_count == 1 || snr > snr_max) snr_max = snr;
}

void ProtocolState::onParseError() { ++parse_errors; }

void ProtocolState::onUnknownType() { ++unknown_type_count; }

void ProtocolState::onOversizedRx(const size_t size) {
  ++oversized_rx_count;
  last_oversized_size = size;
}

void ProtocolState::onDroppedOversizedTx(const char* type, const size_t size) {
  ++dropped_oversized_tx_count;
  last_oversized_type = type ? type : "";
  last_oversized_size = size;
}

void ProtocolState::updateSeq(const uint32_t seq) {
  if (!has_seq_from_peer) {
    last_seq_from_peer = seq;
    has_seq_from_peer = true;
    return;
  }
  if (seq <= last_seq_from_peer) return;  // reboot or wrap
  const uint32_t gap = seq - last_seq_from_peer - 1;
  if (gap > 0) {
    packets_lost_estimate += gap;
    packets_expected += gap;
  }
  packets_expected += 1;
  last_seq_from_peer = seq;
  if (packets_expected > 0) {
    packet_loss_percent =
        100.0f * static_cast<float>(packets_lost_estimate) / static_cast<float>(packets_expected);
  }
}

void ProtocolState::updateLinkHealth(const unsigned long now_ms) {
  unsigned long age = 0;
  if (last_seen_ms > 0 && now_ms >= last_seen_ms) age = now_ms - last_seen_ms;

  int score = 100;
  warning = "";

  if (!connected || last_seen_ms == 0) {
    score = 0;
    warning = "нет связи";
  } else if (age > kLinkHealthDeadMs) {
    score = 0;
    warning = "связь потеряна >10с";
  } else if (age > kLinkHealthDegradeMs) {
    score -= 40;
    warning = "давно не видели peer";
  } else if (age > kLinkHealthOkMs) {
    score -= 15;
  }

  if (packet_loss_percent > 20.0f) {
    score -= 25;
    if (warning.length() == 0) warning = "высокая потеря пакетов";
  } else if (packet_loss_percent > 5.0f) {
    score -= 10;
  }

  if (parse_errors > 10) score -= 15;

  if (rssi_last < -110) {
    score -= 20;
    if (warning.length() == 0) warning = "слабый RSSI";
  } else if (rssi_last < -95) {
    score -= 10;
  }

  if (snr_last < 0.0f) {
    score -= 10;
    if (warning.length() == 0) warning = "низкий SNR";
  }

  if (score < 0) score = 0;
  if (score > 100) score = 100;
  link_health_score = score;
}

void ProtocolState::onPingSent(const String& mid, const unsigned long now_ms) {
  last_ping_mid = mid;
  sent_ping_ts = now_ms;
  ping_pending = true;
  ++ping_sent_count;
}

bool ProtocolState::onPongReceived(const char* reply_to, const unsigned long now_ms) {
  if (!ping_pending || reply_to == nullptr || last_ping_mid.length() == 0) return false;
  if (strcmp(reply_to, last_ping_mid.c_str()) != 0) return false;
  ping_pending = false;
  ++pong_received_count;
  if (sent_ping_ts > 0 && now_ms >= sent_ping_ts) {
    last_rtt_ms = now_ms - sent_ping_ts;
    if (pong_received_count == 1 || last_rtt_ms < rtt_min) rtt_min = last_rtt_ms;
    if (pong_received_count == 1 || last_rtt_ms > rtt_max) rtt_max = last_rtt_ms;
    rtt_avg = (rtt_avg * (pong_received_count - 1) + last_rtt_ms) / pong_received_count;
  }
  return true;
}

void ProtocolState::onPingReceived() { ++ping_received_count; }

void ProtocolState::onPongSent() { ++pong_sent_count; }

void ProtocolState::checkPingTimeout(const unsigned long now_ms) {
  if (!ping_pending || sent_ping_ts == 0) return;
  if (now_ms - sent_ping_ts < kPingTimeoutMs) return;
  ping_pending = false;
  ++ping_timeout_count;
}

void ProtocolState::onRawRx(const String& txt) {
  ++raw_rx_count;
  last_raw_text = txt;
}

void ProtocolState::onRawTx() { ++raw_tx_count; }

void ProtocolState::resetStats() {
  tx_count = rx_count = tx_bytes = rx_bytes = 0;
  parse_errors = oversized_rx_count = dropped_oversized_tx_count = unknown_type_count = 0;
  last_tx_type = last_rx_type = "";
  last_tx_ms = last_rx_ms = 0;
  rssi_min = 0;
  rssi_max = -999;
  snr_min = 99.0f;
  snr_max = -99.0f;
  last_seq_from_peer = 0;
  has_seq_from_peer = false;
  packets_expected = packets_lost_estimate = 0;
  packet_loss_percent = 0.0f;
  link_health_score = 0;
  warning = "";
  last_oversized_type = "";
  last_oversized_size = 0;
  last_ping_mid = "";
  sent_ping_ts = 0;
  ping_pending = false;
  last_rtt_ms = rtt_min = rtt_max = rtt_avg = 0;
  ping_sent_count = pong_received_count = ping_timeout_count = 0;
  ping_received_count = pong_sent_count = 0;
  last_raw_text = "";
  raw_rx_count = raw_tx_count = 0;
}

void ProtocolState::toJson(JsonDocument& doc) const {
  doc["tx_count"] = tx_count;
  doc["rx_count"] = rx_count;
  doc["tx_bytes"] = tx_bytes;
  doc["rx_bytes"] = rx_bytes;
  doc["parse_errors"] = parse_errors;
  doc["oversized_rx_count"] = oversized_rx_count;
  doc["dropped_oversized_tx_count"] = dropped_oversized_tx_count;
  doc["unknown_type_count"] = unknown_type_count;
  doc["last_tx_type"] = last_tx_type;
  doc["last_rx_type"] = last_rx_type;
  doc["last_tx_ms"] = last_tx_ms;
  doc["last_rx_ms"] = last_rx_ms;
  doc["last_seen_age_ms"] = last_seen_ms > 0 ? (millis() - last_seen_ms) : 0;
  doc["connected"] = connected;
  doc["rssi_last"] = rssi_last;
  doc["snr_last"] = snr_last;
  doc["rssi_min"] = rssi_min;
  doc["rssi_max"] = rssi_max;
  doc["snr_min"] = snr_min;
  doc["snr_max"] = snr_max;
  doc["packets_expected"] = packets_expected;
  doc["packets_lost_estimate"] = packets_lost_estimate;
  doc["packet_loss_percent"] = packet_loss_percent;
  doc["link_health_score"] = link_health_score;
  doc["warning"] = warning;
  doc["max_lora_packet_bytes"] = kMaxLoraPacketBytes;
  doc["warn_lora_packet_bytes"] = kWarnLoraPacketBytes;
  doc["dropped_oversized_count"] = dropped_oversized_tx_count;
  doc["last_oversized_type"] = last_oversized_type;
  doc["last_oversized_size"] = last_oversized_size;
  doc["last_ping_mid"] = last_ping_mid;
  doc["last_rtt_ms"] = last_rtt_ms;
  doc["rtt_min"] = rtt_min;
  doc["rtt_max"] = rtt_max;
  doc["rtt_avg"] = rtt_avg;
  doc["ping_sent_count"] = ping_sent_count;
  doc["pong_received_count"] = pong_received_count;
  doc["ping_timeout_count"] = ping_timeout_count;
  doc["ping_received_count"] = ping_received_count;
  doc["pong_sent_count"] = pong_sent_count;
  doc["last_raw_text"] = last_raw_text;
  doc["raw_rx_count"] = raw_rx_count;
  doc["raw_tx_count"] = raw_tx_count;
}
