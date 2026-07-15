#include "usb_serial_nsu_uplink.h"

#include "hardware_config.h"

#include <Arduino.h>

namespace {
constexpr unsigned long kNsuActivityTimeoutMs = 5000;
constexpr unsigned long kPreviewMaxLen = 96;
}  // namespace

void UsbSerialNsuUplink::begin(const bool enabled, const bool protocol_mode,
                                const bool debug_logs_on_serial) {
  enabled_ = enabled;
  protocol_mode_ = protocol_mode;
  debug_logs_on_serial_ = debug_logs_on_serial;
  line_buffer_.reserve(kNsuMaxLineBytes + 4);
}

void UsbSerialNsuUplink::resetStats() {
  stats_ = NsuUplinkStats{};
  line_buffer_ = "";
  dropping_oversized_ = false;
}

bool UsbSerialNsuUplink::connectedHint() const {
  return stats_.last_rx_ms > 0 && (millis() - stats_.last_rx_ms) < kNsuActivityTimeoutMs;
}

bool UsbSerialNsuUplink::hadRecentRx() const {
  return stats_.last_rx_ms > 0 && (millis() - stats_.last_rx_ms) < 2000;
}

bool UsbSerialNsuUplink::hadRecentError() const {
  return last_error_ms_ > 0 && (millis() - last_error_ms_) < 3000;
}

void UsbSerialNsuUplink::noteRouteOk() { last_route_ok_ms_ = millis(); }

void UsbSerialNsuUplink::appendPreview(const String& line) {
  String preview = line;
  preview.trim();
  if (preview.length() > kPreviewMaxLen) preview = preview.substring(0, kPreviewMaxLen);
  stats_.last_rx_line_preview = preview;
}

void UsbSerialNsuUplink::emitError(const char* reason, const char* ack_mid) {
  stats_.last_error = reason ? reason : "error";
  last_error_ms_ = millis();
  if (error_handler_) error_handler_(reason, ack_mid);
}

bool UsbSerialNsuUplink::sendJsonLine(JsonDocument& doc) {
  if (!enabled_) return false;
  String line;
  serializeJson(doc, line);
  line += '\n';
  const size_t written = Serial.write(reinterpret_cast<const uint8_t*>(line.c_str()), line.length());
  Serial.flush();
  if (written > 0) {
    ++stats_.tx_lines;
    stats_.tx_bytes += written;
    stats_.last_tx_type = doc["t"] | "";
  }
  return written == line.length();
}

bool UsbSerialNsuUplink::sendTestLine() {
  JsonDocument doc;
  doc["v"] = 1;
  doc["src"] = "tx";
  doc["dst"] = "nsu";
  doc["t"] = "tx_test";
  doc["mid"] = String("tx-test-") + String(millis());
  doc["ts"] = millis();
  JsonObject p = doc["p"].to<JsonObject>();
  p["text"] = "HELLO_NSU";
  return sendJsonLine(doc);
}

void UsbSerialNsuUplink::processLine(const String& line) {
  const String trimmed = line;
  if (trimmed.length() == 0) return;

  ++stats_.rx_lines;
  stats_.rx_bytes += trimmed.length();
  stats_.last_rx_ms = millis();
  appendPreview(trimmed);

  JsonDocument doc;
  if (deserializeJson(doc, trimmed)) {
    ++stats_.parse_errors;
    stats_.last_error = "invalid_json";
    last_error_ms_ = millis();
    emitError("invalid_json", nullptr);
    return;
  }

  stats_.last_rx_type = doc["t"] | doc["type"] | "";
  stats_.last_error = "";
  if (line_handler_) line_handler_(doc, trimmed);
}

void UsbSerialNsuUplink::update() {
  if (!enabled_) return;

  while (Serial.available() > 0) {
    const int ch = Serial.read();
    if (ch < 0) break;
    stats_.rx_bytes += 1;

    if (dropping_oversized_) {
      if (ch == '\n') dropping_oversized_ = false;
      continue;
    }

    if (ch == '\r') continue;

    if (ch == '\n') {
      processLine(line_buffer_);
      line_buffer_ = "";
      continue;
    }

    if (line_buffer_.length() >= kNsuMaxLineBytes) {
      ++stats_.oversized_lines;
      stats_.last_error = "oversized_line";
      last_error_ms_ = millis();
      line_buffer_ = "";
      dropping_oversized_ = true;
      emitError("oversized_line", nullptr);
      continue;
    }

    line_buffer_ += static_cast<char>(ch);
  }

  stats_.recent_activity = connectedHint();
}

void UsbSerialNsuUplink::getStatusJson(JsonDocument& doc) const {
  doc["enabled"] = enabled_;
  doc["transport"] = "usb_serial";
  doc["protocol"] = "json_lines_v0";
  doc["connected_hint"] = connectedHint();
  doc["usb_protocol_mode"] = protocol_mode_;
  doc["debug_logs_on_usb_serial"] = debug_logs_on_serial_;
  doc["rx_lines"] = stats_.rx_lines;
  doc["tx_lines"] = stats_.tx_lines;
  doc["rx_bytes"] = stats_.rx_bytes;
  doc["tx_bytes"] = stats_.tx_bytes;
  doc["parse_errors"] = stats_.parse_errors;
  doc["oversized_lines"] = stats_.oversized_lines;
  doc["last_rx_type"] = stats_.last_rx_type;
  doc["last_tx_type"] = stats_.last_tx_type;
  doc["last_error"] = stats_.last_error;
  doc["last_rx_line_preview"] = stats_.last_rx_line_preview;
  doc["recent_rx"] = hadRecentRx();
  doc["recent_error"] = hadRecentError();
  doc["recent_route_ok"] = last_route_ok_ms_ > 0 && (millis() - last_route_ok_ms_) < 2000;
}
