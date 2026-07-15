#pragma once

#include <ArduinoJson.h>

#include "protocol_constants.h"

class ProtocolState {
 public:
  uint32_t tx_count = 0;
  uint32_t rx_count = 0;
  uint32_t tx_bytes = 0;
  uint32_t rx_bytes = 0;
  uint32_t parse_errors = 0;
  uint32_t oversized_rx_count = 0;
  uint32_t dropped_oversized_tx_count = 0;
  uint32_t unknown_type_count = 0;

  String last_tx_type;
  String last_rx_type;
  unsigned long last_tx_ms = 0;
  unsigned long last_rx_ms = 0;
  unsigned long last_seen_ms = 0;

  bool connected = false;
  int rssi_last = 0;
  float snr_last = 0.0f;
  int rssi_min = 0;
  int rssi_max = -999;
  float snr_min = 99.0f;
  float snr_max = -99.0f;

  uint32_t last_seq_from_peer = 0;
  bool has_seq_from_peer = false;
  uint32_t packets_expected = 0;
  uint32_t packets_lost_estimate = 0;
  float packet_loss_percent = 0.0f;
  int link_health_score = 0;
  String warning;

  String last_oversized_type;
  size_t last_oversized_size = 0;

  String last_ping_mid;
  unsigned long sent_ping_ts = 0;
  bool ping_pending = false;
  unsigned long last_rtt_ms = 0;
  unsigned long rtt_min = 0;
  unsigned long rtt_max = 0;
  unsigned long rtt_avg = 0;
  uint32_t ping_sent_count = 0;
  uint32_t pong_received_count = 0;
  uint32_t ping_timeout_count = 0;
  uint32_t ping_received_count = 0;
  uint32_t pong_sent_count = 0;

  String last_raw_text;
  uint32_t raw_rx_count = 0;
  uint32_t raw_tx_count = 0;

  void onTx(const char* type, size_t bytes);
  void onRx(const char* type, size_t bytes, int rssi, float snr);
  void onParseError();
  void onUnknownType();
  void onOversizedRx(size_t size);
  void onDroppedOversizedTx(const char* type, size_t size);

  void updateSeq(uint32_t seq);
  void updateLinkHealth(unsigned long now_ms);
  void setConnected(bool value) { connected = value; }

  void onPingSent(const String& mid, unsigned long now_ms);
  bool onPongReceived(const char* reply_to, unsigned long now_ms);
  void onPingReceived();
  void onPongSent();
  void checkPingTimeout(unsigned long now_ms);

  void onRawRx(const String& txt);
  void onRawTx();

  void resetStats();
  void toJson(JsonDocument& doc) const;
};
