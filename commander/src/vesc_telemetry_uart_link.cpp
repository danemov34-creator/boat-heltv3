#include "vesc_telemetry_uart_link.h"

#include "event_log.h"
#include "vesc_uart_config.h"

#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

namespace {

bool typeEq(const char* a, const char* b) {
  return a && b && strcmp(a, b) == 0;
}

bool typeIsVescTelemetryFamily(const char* type) {
  if (!type || !type[0]) return false;
  return typeEq(type, "vesc_gateway_hello") || typeEq(type, "vesc_telemetry") ||
         typeEq(type, "vesc_status") || typeEq(type, "vesc_config_session") ||
         typeEq(type, "vg_hello") || typeEq(type, "vt") || typeEq(type, "vs") ||
         typeEq(type, "vcs");
}

bool getB(JsonObjectConst o, const char* a, const char* b, bool def = false) {
  if (!o[a].isNull()) return o[a] | def;
  if (b && !o[b].isNull()) return o[b] | def;
  return def;
}

void copyStr(char* dest, size_t dest_sz, JsonObjectConst o, const char* a, const char* b = nullptr) {
  const char* v = o[a] | "";
  if (!v[0] && b) v = o[b] | "";
  if (v[0]) strlcpy(dest, v, dest_sz);
}

}  // namespace

bool VescTelemetryUartLink::isRejectedMotorCommandType(const char* type) {
  if (!type || !type[0]) return false;
  // Reject any inbound Commander→gateway motor / control JSON if it appears on the wire.
  static const char* kReject[] = {
      "vesc_set_duty",
      "vesc_set_current",
      "vesc_set_rpm",
      "vesc_set_brake",
      "vesc_motor_cmd",
      "vesc_command",
      "COMM_SET_DUTY",
      "COMM_SET_CURRENT",
      "COMM_SET_CURRENT_BRAKE",
      "COMM_SET_RPM",
      "COMM_SET_POS",
      "set_duty",
      "set_current",
      "set_rpm",
      "throttle",
      "motor_cmd",
  };
  for (const char* r : kReject) {
    if (typeEq(type, r)) return true;
  }
  if (strncmp(type, "COMM_SET_", 9) == 0) return true;
  if (strncmp(type, "vesc_set_", 9) == 0) return true;
  return false;
}

JsonObjectConst VescTelemetryUartLink::payloadOf(JsonObjectConst root) {
  if (!root["p"].isNull() && root["p"].is<JsonObjectConst>()) {
    return root["p"].as<JsonObjectConst>();
  }
  return root;
}

bool VescTelemetryUartLink::begin(EventLog* log) {
  log_ = log;
  status_ = VescStatus{};
  status_.enabled = kVescEnabled;
  status_.rx_pin = kVescUartRxPin;
  status_.tx_pin = kVescUartTxPin;
  status_.uart_num = kVescUartNum;
  status_.baud = kVescUartBaud;
  status_.transport = "uart";
  status_.protocol = "vesc_telemetry_json_lines_v0";
  fault_changed_ = false;
  config_session_changed_ = false;
  was_online_ = false;
  line_len_ = 0;

#if !ARGO_VESC_ENABLED
  return false;
#else
  if (kVescUartNum < 0 || kVescUartNum > 2) {
    strlcpy(status_.last_error, "invalid_uart_num", sizeof(status_.last_error));
    if (log_) log_->warn("vesc", "vesc_uart_begin_failed");
    return false;
  }
  if (kVescUartRxPin < 0) {
    strlcpy(status_.last_error, "invalid_rx_pin", sizeof(status_.last_error));
    if (log_) log_->warn("vesc", "vesc_uart_begin_failed");
    return false;
  }

  serial_ = new HardwareSerial(kVescUartNum);
  // SAFETY: always RX-only — Commander never drives TX (no motor/config commands).
  // Documented TX pin remains in status for wiring docs; HardwareSerial TX = -1.
  const int tx = -1;
  serial_->begin(kVescUartBaud, SERIAL_8N1, kVescUartRxPin, tx);
  status_.configured = true;
  status_.uart_ready = true;
  uart_ready_ = true;
  if (log_) log_->info("vesc", "vesc_uart_begin_ok_rx_only");
  return true;
#endif
}

void VescTelemetryUartLink::resetStats() {
  status_.crc_errors = 0;
  status_.frame_errors = 0;
  status_.rx_lines = 0;
  status_.rx_bytes = 0;
  status_.parse_errors = 0;
  status_.oversized_lines = 0;
  status_.rejected_motor_cmds = 0;
  status_.last_error[0] = '\0';
}

void VescTelemetryUartLink::refreshOnline(const unsigned long now_ms) {
  if (status_.last_telemetry_ms > 0) {
    status_.age_ms = now_ms - status_.last_telemetry_ms;
  } else {
    status_.age_ms = 0;
  }

  const bool telem_fresh =
      status_.last_telemetry_ms > 0 &&
      (now_ms - status_.last_telemetry_ms) <= kVescTelemetryTimeoutMs;
  const bool hello_fresh =
      status_.last_hello_ms > 0 && (now_ms - status_.last_hello_ms) <= kVescHelloTimeoutMs;

  status_.gateway_detected = hello_fresh || telem_fresh || status_.last_status_ms > 0;
  status_.online = telem_fresh;

  if (status_.online != was_online_) {
    was_online_ = status_.online;
    if (log_) {
      if (status_.online) {
        log_->info("vesc", "vesc_online");
      } else {
        log_->warn("vesc", "vesc_offline");
      }
    }
  }
}

void VescTelemetryUartLink::handleMessage(const char* type, JsonObjectConst root,
                                         JsonObjectConst p, const unsigned long now_ms) {
  strlcpy(status_.last_rx_type, type, sizeof(status_.last_rx_type));
  ++status_.rx_lines;

  // Compact aliases: vg_hello / vt / vs / vcs
  const bool is_hello = typeEq(type, "vesc_gateway_hello") || typeEq(type, "vg_hello");
  const bool is_telem = typeEq(type, "vesc_telemetry") || typeEq(type, "vt");
  const bool is_status = typeEq(type, "vesc_status") || typeEq(type, "vs");
  const bool is_cfg = typeEq(type, "vesc_config_session") || typeEq(type, "vcs");

  if (is_hello) {
    status_.last_hello_ms = now_ms;
    status_.gateway_detected = true;
    copyStr(status_.gateway_id, sizeof(status_.gateway_id), p, "gateway_id", "id");
    copyStr(status_.vehicle_id, sizeof(status_.vehicle_id), p, "vehicle_id", "vid");
    copyStr(status_.fw, sizeof(status_.fw), p, "fw", "firmware");
    if (!p["ble"].isNull() || !p["ble_connected"].isNull()) {
      status_.ble_connected = getB(p, "ble_connected", "ble", status_.ble_connected);
    }
    return;
  }

  if (is_cfg) {
    const bool cfg = getB(p, "config_session", "cfg", true);
    if (cfg != status_.config_session) {
      status_.last_config_session = status_.config_session;
      status_.config_session = cfg;
      config_session_changed_ = true;
    } else {
      status_.config_session = cfg;
    }
    status_.ble_connected = getB(p, "ble_connected", "ble", status_.ble_connected);
    status_.polling = getB(p, "polling", "poll", status_.polling);
    status_.polling_paused = getB(p, "polling_paused", "paused", status_.polling_paused);
    status_.last_status_ms = now_ms;
    return;
  }

  if (is_status) {
    status_.last_status_ms = now_ms;
    status_.gateway_detected = true;
    copyStr(status_.gateway_id, sizeof(status_.gateway_id), p, "gateway_id", "id");
    copyStr(status_.vehicle_id, sizeof(status_.vehicle_id), p, "vehicle_id", "vid");
    copyStr(status_.fw, sizeof(status_.fw), p, "fw", "firmware");
    status_.ble_connected = getB(p, "ble_connected", "ble", status_.ble_connected);
    status_.polling = getB(p, "polling", "poll", status_.polling);
    status_.polling_paused = getB(p, "polling_paused", "paused", status_.polling_paused);
    if (!p["config_session"].isNull() || !p["cfg"].isNull()) {
      const bool cfg = getB(p, "config_session", "cfg", status_.config_session);
      if (cfg != status_.config_session) {
        status_.last_config_session = status_.config_session;
        status_.config_session = cfg;
        config_session_changed_ = true;
      }
    }
    if (!p["crc_errors"].isNull()) status_.crc_errors = p["crc_errors"] | status_.crc_errors;
    if (!p["frame_errors"].isNull()) status_.frame_errors = p["frame_errors"] | status_.frame_errors;
    return;
  }

  if (is_telem) {
    status_.last_telemetry_ms = now_ms;
    status_.online = true;

    // Prefer payload; also accept compact keys on root (LoRa-style).
    JsonObjectConst src = p;
    auto pick = [&](const char* a, const char* b) -> JsonVariantConst {
      if (!src[a].isNull()) return src[a];
      if (b && !src[b].isNull()) return src[b];
      if (!root[a].isNull()) return root[a];
      if (b && !root[b].isNull()) return root[b];
      return JsonVariantConst();
    };

    {
      JsonVariantConst v = pick("vin", "v_in");
      if (!v.isNull()) status_.vin = v.as<float>();
    }
    {
      JsonVariantConst v = pick("ib", "battery_current");
      if (!v.isNull()) status_.battery_current = v.as<float>();
      else {
        v = pick("iin", nullptr);
        if (!v.isNull()) status_.battery_current = v.as<float>();
      }
    }
    {
      JsonVariantConst v = pick("im", "motor_current");
      if (!v.isNull()) status_.motor_current = v.as<float>();
      else {
        v = pick("imotor", nullptr);
        if (!v.isNull()) status_.motor_current = v.as<float>();
      }
    }
    {
      JsonVariantConst v = pick("p", "input_power");
      if (!v.isNull()) status_.input_power = v.as<float>();
      else {
        v = pick("pin", nullptr);
        if (!v.isNull()) status_.input_power = v.as<float>();
      }
    }
    {
      JsonVariantConst v = pick("duty", "du");
      if (!v.isNull()) {
        const float raw = v.as<float>();
        // Compact du is duty*1000 int; full duty is 0..1 (or sometimes percent).
        if (typeEq(type, "vt") && fabsf(raw) > 1.5f) {
          status_.duty = raw / 1000.0f;
        } else if (!src["du"].isNull() && src["duty"].isNull() && fabsf(raw) > 1.5f) {
          status_.duty = raw / 1000.0f;
        } else {
          status_.duty = raw;
        }
      }
    }
    {
      JsonVariantConst v = pick("erpm", nullptr);
      if (!v.isNull()) status_.erpm = v.as<int32_t>();
    }
    {
      JsonVariantConst v = pick("temp_mos", "tf");
      if (!v.isNull()) status_.temp_mos = v.as<float>();
    }
    {
      JsonVariantConst v = pick("temp_motor", "tm");
      if (!v.isNull()) status_.temp_motor = v.as<float>();
    }
    {
      JsonVariantConst v = pick("ah", nullptr);
      if (!v.isNull()) status_.ah = v.as<float>();
    }
    {
      JsonVariantConst v = pick("wh", nullptr);
      if (!v.isNull()) status_.wh = v.as<float>();
    }
    {
      JsonVariantConst v = pick("tach", nullptr);
      if (!v.isNull()) status_.tach = v.as<int32_t>();
    }
    {
      JsonVariantConst v = pick("fault_code", "f");
      if (!v.isNull()) {
        const int fault = v.as<int>();
        if (fault != status_.fault_code) {
          status_.last_fault = status_.fault_code;
          status_.fault_code = fault;
          fault_changed_ = true;
        } else {
          status_.fault_code = fault;
        }
      }
    }
    {
      JsonVariantConst v = pick("seq", nullptr);
      if (!v.isNull()) status_.seq = v.as<uint32_t>();
    }
    {
      JsonVariantConst v = pick("ble_connected", "ble");
      if (!v.isNull()) status_.ble_connected = v.as<bool>();
    }
    {
      JsonVariantConst v = pick("config_session", "cfg");
      if (!v.isNull()) {
        const bool cfg = v.as<bool>();
        if (cfg != status_.config_session) {
          status_.last_config_session = status_.config_session;
          status_.config_session = cfg;
          config_session_changed_ = true;
        }
      }
    }
    {
      JsonVariantConst v = pick("polling", "poll");
      if (!v.isNull()) status_.polling = v.as<bool>();
    }
    {
      JsonVariantConst v = pick("polling_paused", "paused");
      if (!v.isNull()) status_.polling_paused = v.as<bool>();
    }
    {
      const char* src_name = p["source"] | root["source"] | p["src"] | "";
      if (src_name[0]) {
        if (strcmp(src_name, "vesc_tool") == 0 || strcmp(src_name, "tool") == 0) {
          strlcpy(status_.source, "vesc_tool", sizeof(status_.source));
        } else {
          strlcpy(status_.source, "gateway_poll", sizeof(status_.source));
        }
      } else if (!status_.source[0]) {
        strlcpy(status_.source, "gateway_poll", sizeof(status_.source));
      }
    }
    copyStr(status_.gateway_id, sizeof(status_.gateway_id), p, "gateway_id", "id");
    if (!root["id"].isNull() && !status_.gateway_id[0]) {
      copyStr(status_.gateway_id, sizeof(status_.gateway_id), root, "id", nullptr);
    }
    copyStr(status_.vehicle_id, sizeof(status_.vehicle_id), p, "vehicle_id", "vid");
    if (!root["vid"].isNull() && !status_.vehicle_id[0]) {
      copyStr(status_.vehicle_id, sizeof(status_.vehicle_id), root, "vid", nullptr);
    }
    return;
  }
}

bool VescTelemetryUartLink::ingestLine(const char* line, const unsigned long now_ms) {
  if (!line || line[0] != '{') return false;
  JsonDocument doc;
  if (deserializeJson(doc, line)) {
    ++status_.parse_errors;
    strlcpy(status_.last_error, "json_parse", sizeof(status_.last_error));
    if (log_) log_->warn("vesc", "vesc_parse_error");
    return false;
  }

  JsonObjectConst root = doc.as<JsonObjectConst>();
  const char* type = root["t"] | root["type"] | "";
  if (!type[0]) {
    ++status_.parse_errors;
    strlcpy(status_.last_error, "missing_type", sizeof(status_.last_error));
    return false;
  }

  if (isRejectedMotorCommandType(type)) {
    ++status_.rejected_motor_cmds;
    strlcpy(status_.last_error, "rejected_motor_cmd", sizeof(status_.last_error));
    if (log_) log_->warn("vesc", "vesc_reject_motor_cmd");
    return false;
  }

  if (!typeIsVescTelemetryFamily(type)) {
    // Ignore unrelated JSON on the same UART.
    return false;
  }

  handleMessage(type, root, payloadOf(root), now_ms);
  return true;
}

void VescTelemetryUartLink::update(const unsigned long now_ms) {
#if !ARGO_VESC_ENABLED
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
      ++status_.frame_errors;
      line_len_ = 0;
      strlcpy(status_.last_error, "oversized_line", sizeof(status_.last_error));
      continue;
    }
    line_buf_[line_len_++] = c;
  }

  refreshOnline(now_ms);
#endif
}

bool VescTelemetryUartLink::faultChanged() {
  if (!fault_changed_) return false;
  fault_changed_ = false;
  return true;
}

bool VescTelemetryUartLink::configSessionChanged() {
  if (!config_session_changed_) return false;
  config_session_changed_ = false;
  return true;
}

bool VescTelemetryUartLink::telemetryFresh(const unsigned long now_ms) const {
  if (status_.last_telemetry_ms == 0) return false;
  return (now_ms - status_.last_telemetry_ms) <= kVescTelemetryFreshMs;
}

void VescTelemetryUartLink::toJson(JsonDocument& doc) const {
  doc["enabled"] = status_.enabled;
  doc["configured"] = status_.configured;
  doc["uart_ready"] = status_.uart_ready;
  doc["transport"] = status_.transport;
  doc["protocol"] = status_.protocol;
  doc["rx_pin"] = status_.rx_pin;
  doc["tx_pin"] = status_.tx_pin;
  doc["uart_num"] = status_.uart_num;
  doc["baud"] = status_.baud;
  doc["rx_only"] = true;

  doc["gateway_detected"] = status_.gateway_detected;
  doc["gateway_id"] = status_.gateway_id;
  doc["vehicle_id"] = status_.vehicle_id;
  doc["fw"] = status_.fw;

  doc["online"] = status_.online;
  doc["vin"] = status_.vin;
  doc["battery_current"] = status_.battery_current;
  doc["ib"] = status_.battery_current;
  doc["motor_current"] = status_.motor_current;
  doc["im"] = status_.motor_current;
  doc["input_power"] = status_.input_power;
  doc["duty"] = status_.duty;
  doc["erpm"] = status_.erpm;
  doc["temp_mos"] = status_.temp_mos;
  doc["temp_motor"] = status_.temp_motor;
  doc["ah"] = status_.ah;
  doc["wh"] = status_.wh;
  doc["tach"] = status_.tach;
  doc["fault_code"] = status_.fault_code;
  doc["last_fault"] = status_.last_fault;

  doc["ble_connected"] = status_.ble_connected;
  doc["config_session"] = status_.config_session;
  doc["polling"] = status_.polling;
  doc["polling_paused"] = status_.polling_paused;

  doc["age_ms"] = status_.age_ms;
  doc["last_telemetry_ms"] = status_.last_telemetry_ms;
  doc["last_hello_ms"] = status_.last_hello_ms;
  doc["last_status_ms"] = status_.last_status_ms;

  doc["crc_errors"] = status_.crc_errors;
  doc["frame_errors"] = status_.frame_errors;
  doc["rx_lines"] = status_.rx_lines;
  doc["rx_bytes"] = status_.rx_bytes;
  doc["parse_errors"] = status_.parse_errors;
  doc["oversized_lines"] = status_.oversized_lines;
  doc["rejected_motor_cmds"] = status_.rejected_motor_cmds;
  doc["seq"] = status_.seq;
  doc["source"] = status_.source;
  doc["last_rx_type"] = status_.last_rx_type;
  doc["last_error"] = status_.last_error;

  // Explicit: no motor control surface.
  doc["motor_control_allowed"] = false;
}

void VescTelemetryUartLink::fillCompactVt(JsonObject dest) const {
  // Keep LoRa frame small (~180B target, 220B MTU). Omit empty/zero optionals.
  // Truncate long ids so worst-case stays under MTU.
  dest["t"] = "vt";
  dest["v"] = 1;
  if (status_.gateway_id[0]) {
    char id_short[13];
    strlcpy(id_short, status_.gateway_id, sizeof(id_short));
    dest["id"] = id_short;
  }
  if (status_.vehicle_id[0]) {
    char vid_short[13];
    strlcpy(vid_short, status_.vehicle_id, sizeof(vid_short));
    dest["vid"] = vid_short;
  }
  if (status_.seq) dest["seq"] = status_.seq;
  if (status_.vin != 0.0f) dest["vin"] = status_.vin;
  dest["ib"] = status_.battery_current;
  dest["im"] = status_.motor_current;
  if (status_.input_power != 0.0f) dest["p"] = status_.input_power;
  dest["du"] = static_cast<int>(lroundf(status_.duty * 1000.0f));
  dest["erpm"] = status_.erpm;
  if (status_.temp_mos != 0.0f) dest["tf"] = status_.temp_mos;
  if (status_.temp_motor != 0.0f) dest["tm"] = status_.temp_motor;
  dest["f"] = status_.fault_code;
  if (status_.ble_connected) dest["ble"] = 1;
  if (status_.config_session) dest["cfg"] = 1;
}
