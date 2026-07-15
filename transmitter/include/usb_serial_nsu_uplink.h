#pragma once

#include <ArduinoJson.h>

#include <functional>

struct NsuUplinkStats {
  uint32_t rx_lines = 0;
  uint32_t tx_lines = 0;
  uint32_t rx_bytes = 0;
  uint32_t tx_bytes = 0;
  uint32_t parse_errors = 0;
  uint32_t oversized_lines = 0;
  String last_rx_type;
  String last_tx_type;
  String last_error;
  String last_rx_line_preview;
  unsigned long last_rx_ms = 0;
  bool recent_activity = false;
};

class UsbSerialNsuUplink {
 public:
  using LineHandlerFn = std::function<void(JsonDocument& doc, const String& raw_line)>;
  using ErrorHandlerFn = std::function<void(const char* reason, const char* ack_mid)>;

  void begin(bool enabled, bool protocol_mode, bool debug_logs_on_serial);
  void setLineHandler(LineHandlerFn handler) { line_handler_ = handler; }
  void setErrorHandler(ErrorHandlerFn handler) { error_handler_ = handler; }

  void update();
  bool sendJsonLine(JsonDocument& doc);
  bool sendTestLine();
  void resetStats();
  void getStatusJson(JsonDocument& doc) const;

  const NsuUplinkStats& stats() const { return stats_; }
  bool connectedHint() const;
  bool hadRecentRx() const;
  bool hadRecentError() const;
  void noteRouteOk();

 private:
  bool enabled_ = true;
  bool protocol_mode_ = true;
  bool debug_logs_on_serial_ = false;
  LineHandlerFn line_handler_;
  ErrorHandlerFn error_handler_;
  NsuUplinkStats stats_;

  String line_buffer_;
  bool dropping_oversized_ = false;
  unsigned long last_route_ok_ms_ = 0;
  unsigned long last_error_ms_ = 0;

  void processLine(const String& line);
  void emitError(const char* reason, const char* ack_mid);
  void appendPreview(const String& line);
};
