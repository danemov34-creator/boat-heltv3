#pragma once

#include "vesc_types.h"

class EventLog;

/**
 * VESC Gateway UART telemetry/config bridge (Commander side).
 * Conceptual name: VescTelemetryUartAdapter — RX JSON Lines only.
 *
 * SAFETY: Does not send motor commands, COMM_SET_DUTY/CURRENT/RPM, throttle,
 * or raw VESC passthrough. Rejects inbound motor-command JSON if observed.
 * No TX motor API is exposed from this link.
 */
class VescTelemetryUartLink {
 public:
  bool begin(EventLog* log);
  void update(unsigned long now_ms);
  void resetStats();
  bool ingestLine(const char* line, unsigned long now_ms);

  const VescStatus& status() const { return status_; }
  void toJson(JsonDocument& doc) const;
  void fillCompactVt(JsonObject dest) const;

  /** True once after fault_code changes; clears pending flag. */
  bool faultChanged();
  /** True once after config_session changes; clears pending flag. */
  bool configSessionChanged();

  /** Telemetry considered fresh for LoRa snapshot. */
  bool telemetryFresh(unsigned long now_ms) const;

 private:
  void handleMessage(const char* type, JsonObjectConst root, JsonObjectConst p,
                     unsigned long now_ms);
  void refreshOnline(unsigned long now_ms);
  static bool isRejectedMotorCommandType(const char* type);
  static JsonObjectConst payloadOf(JsonObjectConst root);

  EventLog* log_ = nullptr;
  HardwareSerial* serial_ = nullptr;
  VescStatus status_{};
  bool uart_ready_ = false;
  bool fault_changed_ = false;
  bool config_session_changed_ = false;
  bool was_online_ = false;

  static constexpr size_t kLineCap = 512;
  char line_buf_[kLineCap];
  size_t line_len_ = 0;
};
