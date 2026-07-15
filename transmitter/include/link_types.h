#pragma once

#include <Arduino.h>

enum class LinkPolicyMode : uint8_t {
  AUTO = 0,
  MANUAL,
  DUAL_SAFE,
  FAILOVER,
  BROADCAST_ALL_SAFE
};

const char* linkPolicyModeToString(LinkPolicyMode mode);
LinkPolicyMode linkPolicyModeFromString(const char* s);
bool linkPolicyModeImplemented(LinkPolicyMode mode);

struct LinkCapabilities {
  bool rssi = false;
  bool snr = false;
  bool packet_loss = false;
  bool rtt = false;
  bool tx_power_control = false;
  bool frequency_control = false;
  bool channel_control = false;
  bool air_rate_control = false;
  bool broadcast = true;
  bool unicast = true;
  bool ack = false;
  bool range_test = false;
};

struct LinkMetrics {
  String name;
  String transport;
  bool enabled = false;
  bool available = false;
  bool selected = false;
  const char* role = "none";
  int health_score = 0;
  int rssi_last = 0;
  int rssi_min = 0;
  int rssi_max = 0;
  float snr_last = 0.0f;
  float snr_min = 0.0f;
  float snr_max = 0.0f;
  float packet_loss_percent = 0.0f;
  unsigned long rtt_last_ms = 0;
  unsigned long rtt_avg_ms = 0;
  unsigned long last_seen_age_ms = 0;
  uint32_t tx_count = 0;
  uint32_t rx_count = 0;
  uint32_t tx_bytes = 0;
  uint32_t rx_bytes = 0;
  uint32_t parse_errors = 0;
  uint32_t oversized_drops = 0;
  uint32_t retry_count = 0;
  uint32_t error_count = 0;
  int8_t tx_power_dbm = 0;
  uint32_t frequency_hz = 0;
  uint32_t bandwidth_hz = 0;
  uint8_t spreading_factor = 0;
  uint8_t coding_rate = 0;
  uint8_t sync_word = 0;
  String warning;
  String status_note;
};

struct LinkHistoryEntry {
  unsigned long timestamp_ms = 0;
  int health_score = 0;
  int rssi = 0;
  float snr = 0.0f;
  float packet_loss_percent = 0.0f;
  unsigned long rtt_ms = 0;
  uint32_t tx_count = 0;
  uint32_t rx_count = 0;
  unsigned long last_seen_age_ms = 0;
};
