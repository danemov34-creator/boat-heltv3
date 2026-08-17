#include "navbus_link.h"

#include "event_log.h"
#include "navbus_config.h"

#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

bool NavBusLink::begin(EventLog* log) {
  log_ = log;
  status_ = NavStatus{};
  status_.enabled = kNavBusEnabled;
  status_.rx_pin = kNavBusUartRxPin;
  status_.tx_pin = kNavBusUartTxPin;
  status_.baud = kNavBusUartBaud;
  status_.transport = "uart";
  status_.protocol = "navbus_json_lines_v0";

#if !ARGO_NAVBUS_ENABLED
  return false;
#else
  if (kNavBusUartNum < 0 || kNavBusUartNum > 2) {
    strlcpy(status_.last_error, "invalid_uart_num", sizeof(status_.last_error));
    if (log_) log_->warn("navbus", "navbus_uart_begin_failed");
    return false;
  }
  serial_ = new HardwareSerial(kNavBusUartNum);
  serial_->begin(kNavBusUartBaud, SERIAL_8N1, kNavBusUartRxPin, kNavBusUartTxPin);
  status_.configured = true;
  uart_ready_ = true;
  if (log_) log_->info("navbus", "navbus_uart_begin_ok");
  return true;
#endif
}

void NavBusLink::resetStats() {
  status_.rx_count = 0;
  status_.rx_bytes = 0;
  status_.parse_errors = 0;
  status_.oversized_lines = 0;
  status_.last_error[0] = '\0';
}

void NavBusLink::refreshConnected(const unsigned long now_ms) {
  const bool ok =
      status_.last_hb_ms > 0 && (now_ms - status_.last_hb_ms) <= kNavBusHbTimeoutMs;
  if (status_.last_hb_ms > 0) {
    status_.heartbeat_age_ms = now_ms - status_.last_hb_ms;
  } else {
    status_.heartbeat_age_ms = 0;
  }

  if (ok != was_connected_) {
    was_connected_ = ok;
    if (log_) {
      if (ok) {
        log_->info("navbus", "navbus_connected");
      } else {
        log_->warn("navbus", "navbus_lost");
      }
    }
  }
  status_.connected = ok;
  if (status_.last_gps_ms > 0) {
    status_.gps_age_ms = status_.gps_source_age_ms + (now_ms - status_.last_gps_ms);
  } else {
    status_.gps_age_ms = 0;
  }
}

void NavBusLink::handleMessage(const char* type, const JsonObjectConst envelope,
                               const JsonObjectConst p, const unsigned long now_ms) {
  strlcpy(status_.last_rx_type, type, sizeof(status_.last_rx_type));
  ++status_.rx_count;

  if (strcmp(type, "nav_hb") == 0) {
    status_.last_hb_ms = now_ms;
    const char* nav_id = p["nav_id"] | "";
    const char* vehicle_id = p["vehicle_id"] | "";
    if (nav_id[0]) strlcpy(status_.nav_id, nav_id, sizeof(status_.nav_id));
    if (vehicle_id[0]) strlcpy(status_.vehicle_id, vehicle_id, sizeof(status_.vehicle_id));
    return;
  }

  if (strcmp(type, "nav_gps") == 0) {
    status_.gps_fix = static_cast<uint8_t>(p["fix"] | 0);
    status_.gps_sats = static_cast<uint8_t>(p["sats"] | 0);
    const bool coordinates_present = !p["lat"].isNull() && !p["lon"].isNull();
    const double reported_lat = p["lat"] | 0.0;
    const double reported_lon = p["lon"] | 0.0;
    const bool zero_reset = reported_lat == 0.0 && reported_lon == 0.0;
    status_.gps_has_fix =
        p["has_fix"].isNull() ? status_.gps_fix >= 2 : (p["has_fix"] | false);
    status_.gps_location_valid =
        p["valid_location"].isNull() ? (coordinates_present && !zero_reset)
                                     : (p["valid_location"] | false);
    status_.gps_location_valid = status_.gps_has_fix && status_.gps_location_valid &&
                                 coordinates_present && !zero_reset;
    if (status_.gps_location_valid) {
      status_.lat = reported_lat;
      status_.lon = reported_lon;
    }
    status_.alt_m = p["alt_m"] | 0.0f;
    status_.hdop = p["hdop"] | 99.99f;
    status_.speed_kmph = p["speed_kmph"] | 0.0f;
    status_.course_deg = p["course_deg"] | 0.0f;
    status_.gps_ok = p["ok"].isNull()
                         ? (status_.gps_fix > 0 || status_.gps_sats > 0)
                         : (p["ok"] | false);
    if (status_.gps_has_fix) status_.gps_ok = true;
    status_.gps_seq =
        p["seq"].isNull() ? (envelope["seq"] | 0U) : (p["seq"] | 0U);
    status_.gps_source_uptime_ms =
        p["uptime_ms"].isNull()
            ? (envelope["ts"] | static_cast<unsigned long>(0))
            : (p["uptime_ms"] | static_cast<unsigned long>(0));
    status_.gps_source_age_ms = p["age_ms"] | static_cast<unsigned long>(0);
    status_.gps_age_ms = status_.gps_source_age_ms;
    status_.last_gps_ms = now_ms;
    return;
  }

  if (strcmp(type, "nav_imu") == 0) {
    status_.roll_deg = p["roll_deg"] | 0.0f;
    status_.pitch_deg = p["pitch_deg"] | 0.0f;
    status_.yaw_deg = p["yaw_deg"] | 0.0f;
    status_.ax = p["ax"] | 0.0f;
    status_.ay = p["ay"] | 0.0f;
    status_.az = p["az"] | 0.0f;
    status_.gx = p["gx"] | 0.0f;
    status_.gy = p["gy"] | 0.0f;
    status_.gz = p["gz"] | 0.0f;
    // Prefer explicit ok; otherwise treat non-trivial packet as OK for UI.
    if (!p["ok"].isNull()) {
      status_.imu_ok = p["ok"] | false;
    } else {
      status_.imu_ok = true;
    }
    if (fabsf(status_.yaw_deg) > 0.01f || fabsf(status_.roll_deg) > 0.01f ||
        fabsf(status_.pitch_deg) > 0.01f || fabsf(status_.az) > 0.5f) {
      status_.imu_ok = true;
    }
    return;
  }

  if (strcmp(type, "nav_status") == 0) {
    status_.gps_ok = p["gps_ok"] | status_.gps_ok;
    // Do not force imu_ok false if a fresher nav_imu already proved sensors live.
    if (!p["imu_ok"].isNull()) {
      const bool reported = p["imu_ok"] | false;
      if (reported) status_.imu_ok = true;
    }
    status_.ultrasonic_ok = p["ultrasonic_ok"] | false;
    status_.sensors_ok = p["sensors_ok"] | false;
    return;
  }
}

bool NavBusLink::ingestLine(const char* line, const unsigned long now_ms) {
  if (!line || line[0] != '{') return false;
  JsonDocument doc;
  if (deserializeJson(doc, line)) {
    ++status_.parse_errors;
    strlcpy(status_.last_error, "json_parse", sizeof(status_.last_error));
    if (log_) log_->warn("navbus", "navbus_parse_error");
    return false;
  }
  const char* type = doc["t"] | "";
  if (!type[0]) return false;
  if (strncmp(type, "nav_", 4) != 0) return false;
  JsonObjectConst p = doc["p"];
  handleMessage(type, doc.as<JsonObjectConst>(), p, now_ms);
  return true;
}

void NavBusLink::update(const unsigned long now_ms) {
#if !ARGO_NAVBUS_ENABLED
  (void)now_ms;
  return;
#else
  if (!uart_ready_ || !serial_) return;

  while (serial_->available() > 0) {
    const char c = static_cast<char>(serial_->read());
    ++status_.rx_bytes;
    if (c == '\n' || c == '\r') {
      if (line_len_ > 0) {
        line_buf_[line_len_] = '\0';
        ingestLine(line_buf_, now_ms);
        line_len_ = 0;
      }
      continue;
    }
    if (line_len_ + 1 >= kLineCap) {
      ++status_.oversized_lines;
      line_len_ = 0;
      strlcpy(status_.last_error, "oversized_line", sizeof(status_.last_error));
      continue;
    }
    line_buf_[line_len_++] = c;
  }

  refreshConnected(now_ms);
#endif
}

void NavBusLink::toJson(JsonDocument& doc) const {
  doc["enabled"] = status_.enabled;
  doc["configured"] = status_.configured;
  doc["transport"] = status_.transport;
  doc["protocol"] = status_.protocol;
  doc["rx_pin"] = status_.rx_pin;
  doc["tx_pin"] = status_.tx_pin;
  doc["baud"] = status_.baud;
  doc["connected"] = status_.connected;
  doc["heartbeat_age_ms"] = status_.heartbeat_age_ms;
  doc["rx_count"] = status_.rx_count;
  doc["rx_bytes"] = status_.rx_bytes;
  doc["parse_errors"] = status_.parse_errors;
  doc["oversized_lines"] = status_.oversized_lines;
  doc["last_rx_type"] = status_.last_rx_type;
  doc["last_error"] = status_.last_error;
  doc["nav_id"] = status_.nav_id;
  doc["vehicle_id"] = status_.vehicle_id;
  doc["gps_ok"] = status_.gps_ok;
  doc["gps_has_fix"] = status_.gps_has_fix;
  doc["gps_location_valid"] = status_.gps_location_valid;
  doc["gps_fix"] = status_.gps_fix;
  doc["gps_sats"] = status_.gps_sats;
  doc["gps_seq"] = status_.gps_seq;
  doc["gps_source_uptime_ms"] = status_.gps_source_uptime_ms;
  doc["gps_age_ms"] = status_.gps_age_ms;
  if (status_.gps_has_fix && status_.gps_location_valid) {
    doc["lat"] = status_.lat;
    doc["lon"] = status_.lon;
  }
  doc["alt_m"] = status_.alt_m;
  doc["hdop"] = status_.hdop;
  doc["speed_kmph"] = status_.speed_kmph;
  doc["course_deg"] = status_.course_deg;
  doc["imu_ok"] = status_.imu_ok;
  doc["roll_deg"] = status_.roll_deg;
  doc["pitch_deg"] = status_.pitch_deg;
  doc["yaw_deg"] = status_.yaw_deg;
  doc["ax"] = status_.ax;
  doc["ay"] = status_.ay;
  doc["az"] = status_.az;
  doc["gx"] = status_.gx;
  doc["gy"] = status_.gy;
  doc["gz"] = status_.gz;
  doc["ultrasonic_ok"] = status_.ultrasonic_ok;
  doc["sensors_ok"] = status_.sensors_ok;
}

void NavBusLink::fillHeartbeatCompact(JsonObject dest) const {
  if (!status_.connected) {
    dest["nav"] = false;
    return;
  }
  dest["nav"] = true;
  dest["gps"] = status_.gps_fix;
  dest["f"] = status_.gps_has_fix && status_.gps_location_valid;
  dest["sats"] = status_.gps_sats;
  dest["q"] = status_.gps_seq;
  dest["u"] = status_.gps_source_uptime_ms;
  dest["a"] = status_.gps_age_ms;
  dest["imu"] = status_.imu_ok;
}
