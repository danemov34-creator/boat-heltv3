#include "gps_uart_link.h"

#include "event_log.h"
#include "gps_uart_config.h"

#include <TinyGPSPlus.h>
#include <string.h>

namespace {

TinyGPSPlus g_parser;

const char* statusCodeFromState(const GpsUartStatus& status) {
  if (!status.enabled) return "no_data";
  if (status.failed_checksum_count > 0 && status.valid_sentence_count == 0) return "checksum_error";
  if (!status.gps_ok) {
    if (status.rx_bytes == 0) return "no_data";
    return "stale";
  }
  if (status.has_fix) return "ok_fix";
  return "no_fix";
}

}  // namespace

const char* gpsUartStatusToString(const char* code) { return code ? code : "no_data"; }

const char* gpsSensorSummaryFromStatus(const GpsUartStatus& status) {
  if (!status.enabled) return "unknown";
  const char* code = statusCodeFromState(status);
  if (strcmp(code, "ok_fix") == 0) return "present_fix";
  if (strcmp(code, "no_fix") == 0) return "present_no_fix";
  if (strcmp(code, "stale") == 0) return "present_stale";
  if (strcmp(code, "checksum_error") == 0) return "present_error";
  return "present_no_data";
}

void fillGpsPassportJson(JsonObject gps, const GpsUartStatus& status) {
  const char* code = statusCodeFromState(status);
  gps["present"] = status.enabled;
  gps["source"] = "uart";
  gps["ok"] = status.gps_ok;
  gps["has_fix"] = status.has_fix;
  gps["status"] = code;
  gps["sats"] = status.sats;
  if (status.hdop > 0.0f) {
    gps["hdop"] = status.hdop;
  } else {
    gps["hdop"].set(nullptr);
  }
  if (status.has_fix && status.valid_location) {
    gps["lat"] = status.lat;
    gps["lon"] = status.lon;
    gps["altitude_m"] = status.altitude_m;
    gps["speed_mps"] = status.speed_mps;
    gps["course_deg"] = status.course_deg;
  } else {
    gps["lat"].set(nullptr);
    gps["lon"].set(nullptr);
    gps["altitude_m"].set(nullptr);
    gps["speed_mps"].set(nullptr);
    gps["course_deg"].set(nullptr);
  }
  gps["age_ms"] = status.age_ms;
  gps["rx_bytes"] = status.rx_bytes;
  gps["sentences"] = status.sentence_count;
  gps["checksum_fail"] = status.failed_checksum_count;
  gps["raw_nmea_available"] = true;
}

void fillGpsVehicleStatusJson(JsonObject gps, const GpsUartStatus& status) {
  gps["ok"] = status.gps_ok;
  gps["has_fix"] = status.has_fix;
  gps["sats"] = status.sats;
  if (status.hdop > 0.0f) {
    gps["hdop"] = status.hdop;
  } else {
    gps["hdop"].set(nullptr);
  }
  if (status.has_fix && status.valid_location) {
    gps["lat"] = status.lat;
    gps["lon"] = status.lon;
  } else {
    gps["lat"].set(nullptr);
    gps["lon"].set(nullptr);
  }
  gps["age_ms"] = status.age_ms;
  gps["checksum_fail"] = status.failed_checksum_count;
}

void fillGpsCompactJson(JsonObject gu, const GpsUartStatus& status, const bool include_coords) {
  const char* code = statusCodeFromState(status);
  gu["ok"] = status.gps_ok;
  gu["fx"] = status.has_fix;
  gu["st"] = code;
  gu["sat"] = status.sats;
  if (status.hdop > 0.0f) gu["hd"] = status.hdop;
  gu["age"] = status.age_ms;
  gu["rx"] = status.rx_bytes;
  gu["sn"] = status.sentence_count;
  gu["ck"] = status.failed_checksum_count;
  if (include_coords && status.has_fix && status.valid_location) {
    gu["lat"] = status.lat;
    gu["lon"] = status.lon;
    if (status.altitude_m != 0.0f) gu["alt"] = status.altitude_m;
    if (status.speed_mps > 0.0f) gu["spd"] = status.speed_mps;
    if (status.course_deg > 0.0f) gu["crs"] = status.course_deg;
  }
}

bool GpsUartLink::begin(EventLog* log) {
  log_ = log;
  status_ = GpsUartStatus{};
  status_.enabled = kGpsUartEnabled;
  status_.uart_num = kGpsUartNum;
  status_.tx_pin = kGpsUartTxPin;
  status_.rx_pin = kGpsUartRxPin;
  status_.baud = kGpsUartBaud;

  if (!kGpsUartEnabled) return false;

  if (kGpsUartNum < 0 || kGpsUartNum > 2) {
    if (log_) log_->warn("gps", "gps_uart_invalid_num");
    return false;
  }

  serial_ = new HardwareSerial(kGpsUartNum);
  serial_->begin(kGpsUartBaud, SERIAL_8N1, kGpsUartRxPin, kGpsUartTxPin);
  uart_ready_ = true;
  status_.configured = true;
  status_.last_update_ms = millis();
  if (log_) log_->info("gps", "gps_uart_begin_ok");
  return true;
}

uint8_t GpsUartLink::deriveFixType() {
  if (g_parser.location.isValid()) {
    if (g_parser.altitude.isValid()) return 3;
    return 2;
  }
  if (g_parser.satellites.isValid() && g_parser.satellites.value() > 0) return 1;
  return 0;
}

void GpsUartLink::updateDerivedStatus(const unsigned long now_ms) {
  if (status_.last_byte_ms > 0 && (now_ms - status_.last_byte_ms) > kGpsNoBytesTimeoutMs) {
    status_.gps_ok = false;
  } else if (status_.rx_bytes > 0) {
    status_.gps_ok = true;
  }

  const uint8_t fix_type = deriveFixType();
  status_.fix_type = fix_type;
  status_.has_fix = fix_type >= 2;
  status_.valid_location = g_parser.location.isValid();
  status_.sats =
      g_parser.satellites.isValid() ? static_cast<uint8_t>(g_parser.satellites.value()) : 0;
  status_.hdop = g_parser.hdop.isValid() ? static_cast<float>(g_parser.hdop.hdop()) : 0.0f;
  status_.lat = g_parser.location.isValid() ? g_parser.location.lat() : 0.0;
  status_.lon = g_parser.location.isValid() ? g_parser.location.lng() : 0.0;
  if (status_.lat == 0.0 && status_.lon == 0.0) status_.valid_location = false;
  status_.has_fix = status_.has_fix && status_.valid_location;
  status_.altitude_m =
      g_parser.altitude.isValid() ? static_cast<float>(g_parser.altitude.meters()) : 0.0f;
  status_.speed_mps = g_parser.speed.isValid() ? static_cast<float>(g_parser.speed.mps()) : 0.0f;
  status_.course_deg = g_parser.course.isValid() ? static_cast<float>(g_parser.course.deg()) : 0.0f;
  status_.age_ms = status_.last_update_ms > 0 ? now_ms - status_.last_update_ms : 0;
}

void GpsUartLink::update(const unsigned long now_ms) {
  if (!uart_ready_ || !serial_) return;

  while (serial_->available() > 0) {
    const char c = static_cast<char>(serial_->read());
    ++status_.rx_bytes;
    status_.last_byte_ms = now_ms;
    status_.last_update_ms = now_ms;

    if (g_parser.encode(c)) {
      sentence_had_valid_ = true;
    }

    if (c == '\n' || c == '\r') {
      if (line_len_ > 0) {
        ++status_.sentence_count;
        if (sentence_had_valid_) {
          ++status_.valid_sentence_count;
        } else {
          ++status_.failed_checksum_count;
        }
        sentence_had_valid_ = false;
        line_len_ = 0;
      }
      continue;
    }

    if (line_len_ + 1 < kLineCap) {
      line_buf_[line_len_++] = c;
    }
  }

  updateDerivedStatus(now_ms);
}
