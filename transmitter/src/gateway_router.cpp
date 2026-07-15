#include "gateway_router.h"

#include "protocol_types.h"

#include <cstring>

namespace {

bool strEqI(const char* a, const char* b) {
  if (!a || !b) return false;
  return strcasecmp(a, b) == 0;
}

bool startsWithI(const char* s, const char* prefix) {
  if (!s || !prefix) return false;
  const size_t n = strlen(prefix);
  return strncasecmp(s, prefix, n) == 0;
}

const char* getStr(const JsonDocument& doc, const char* compact, const char* legacy) {
  if (doc[compact].is<const char*>()) return doc[compact];
  if (legacy && doc[legacy].is<const char*>()) return doc[legacy];
  return "";
}

bool typeIs(const char* type, const char* compact, const char* legacy) {
  if (!type || !type[0]) return false;
  return strcmp(type, compact) == 0 || (legacy && strcmp(type, legacy) == 0);
}

const char* gpsSensorSummaryFromCompact(const JsonObjectConst& gu) {
  const char* st = gu["st"] | "no_data";
  if (strcmp(st, "ok_fix") == 0) return "present_fix";
  if (strcmp(st, "no_fix") == 0) return "present_no_fix";
  if (strcmp(st, "stale") == 0) return "present_stale";
  if (strcmp(st, "checksum_error") == 0) return "present_error";
  return "present_no_data";
}

void applyGpsPassportFromCompact(JsonObject p, const JsonObjectConst& gu) {
  const bool has_fix = gu["fx"] | false;
  JsonObject sensor_status = p["sensor_status"].to<JsonObject>();
  JsonObject gps = sensor_status["gps"].to<JsonObject>();
  gps["present"] = true;
  gps["source"] = "uart";
  gps["ok"] = gu["ok"] | false;
  gps["has_fix"] = has_fix;
  gps["status"] = gu["st"] | "no_data";
  gps["sats"] = gu["sat"] | 0;
  if (!gu["hd"].isNull()) {
    gps["hdop"] = gu["hd"];
  } else {
    gps["hdop"].set(nullptr);
  }
  if (has_fix && !gu["lat"].isNull()) {
    gps["lat"] = gu["lat"];
    gps["lon"] = gu["lon"];
    if (!gu["alt"].isNull()) gps["altitude_m"] = gu["alt"];
    if (!gu["spd"].isNull()) gps["speed_mps"] = gu["spd"];
    if (!gu["crs"].isNull()) gps["course_deg"] = gu["crs"];
  } else {
    gps["lat"].set(nullptr);
    gps["lon"].set(nullptr);
    gps["altitude_m"].set(nullptr);
    gps["speed_mps"].set(nullptr);
    gps["course_deg"].set(nullptr);
  }
  gps["age_ms"] = gu["age"] | 0;
  gps["rx_bytes"] = gu["rx"] | 0;
  gps["sentences"] = gu["sn"] | 0;
  gps["checksum_fail"] = gu["ck"] | 0;
  gps["raw_nmea_available"] = true;

  JsonObject sensors = p["sensors"].to<JsonObject>();
  sensors["gps"] = gpsSensorSummaryFromCompact(gu);
  sensors["imu"] = "unknown";
  sensors["compass"] = "unknown";
  sensors["barometer"] = "unknown";
}

void applyGpsVehicleStatusFromCompact(JsonObject p, const JsonObjectConst& gu) {
  const bool has_fix = gu["fx"] | false;
  JsonObject gps = p["gps"].to<JsonObject>();
  gps["ok"] = gu["ok"] | false;
  gps["has_fix"] = has_fix;
  gps["sats"] = gu["sat"] | 0;
  if (!gu["hd"].isNull()) {
    gps["hdop"] = gu["hd"];
  } else {
    gps["hdop"].set(nullptr);
  }
  if (has_fix && !gu["lat"].isNull()) {
    gps["lat"] = gu["lat"];
    gps["lon"] = gu["lon"];
  } else {
    gps["lat"].set(nullptr);
    gps["lon"].set(nullptr);
  }
  gps["age_ms"] = gu["age"] | 0;
  gps["checksum_fail"] = gu["ck"] | 0;
}

const char* magnetometerSummaryFromCompact(const JsonObjectConst& mg) {
  if (!(mg["seen"] | false)) return "not_seen";
  const char* st = mg["st"] | "pico2_not_seen";
  if (strcmp(st, "ok") == 0) return (mg["cal"] | false) ? "present_calibrated" : "present_uncalibrated";
  if (strcmp(st, "not_detected") == 0) return "not_detected";
  return "present_uncalibrated";
}

void applyMagPassportFromCompact(JsonObject p, const JsonObjectConst& mg) {
  JsonObject sensor_status = p["sensor_status"].to<JsonObject>();
  JsonObject mag = sensor_status["magnetometer"].to<JsonObject>();
  const bool seen = mg["seen"] | false;
  if (!seen) {
    mag["present"] = false;
    mag["source"] = "pico2_i2c";
    mag["model"] = "MLX90393";
    mag["module"] = "CJMCU-90393";
    mag["ok"] = false;
    mag["status"] = "pico2_not_seen";
    mag["used_for_heading"] = false;
    mag["used_for_control"] = false;
  } else {
    mag["present"] = true;
    mag["source"] = "pico2_i2c";
    mag["model"] = "MLX90393";
    mag["module"] = "CJMCU-90393";
    mag["ok"] = mg["ok"] | false;
    mag["status"] = mg["st"] | "pico2_not_seen";
    mag["calibrated"] = mg["cal"] | false;
    mag["calibration_state"] = (mg["cal"] | false) ? "calibrated" : "uncalibrated";
    mag["age_ms"] = mg["age"] | 0;
    mag["samples"] = mg["sn"] | 0;
    mag["read_errors"] = mg["err"] | 0;
    mag["used_for_heading"] = false;
    mag["used_for_control"] = false;
    if (!mg["x"].isNull()) {
      mag["x_uT"] = mg["x"];
      mag["y_uT"] = mg["y"];
      mag["z_uT"] = mg["z"];
      mag["magnitude_uT"] = mg["mag"];
      mag["temperature_c"] = mg["tmp"];
    }
    JsonObject sensor_node = mag["sensor_node"].to<JsonObject>();
    sensor_node["type"] = "pico2";
    sensor_node["node_id"] = mg["nid"] | "unknown";
    sensor_node["link"] = "local_uart";
  }
  JsonObject sensors = p["sensors"].to<JsonObject>();
  sensors["magnetometer"] = magnetometerSummaryFromCompact(mg);
  if (!sensors["compass"].is<const char*>()) sensors["compass"] = "not_integrated";
}

void applyMagVehicleStatusFromCompact(JsonObject p, const JsonObjectConst& mg) {
  JsonObject mag = p["magnetometer"].to<JsonObject>();
  const bool seen = mg["seen"] | false;
  if (!seen) {
    mag["present"] = false;
    mag["source"] = "pico2_i2c";
    mag["model"] = "MLX90393";
    mag["status"] = "pico2_not_seen";
    mag["ok"] = false;
    mag["used_for_heading"] = false;
    mag["used_for_control"] = false;
    return;
  }
  mag["present"] = true;
  mag["source"] = "pico2_i2c";
  mag["model"] = "MLX90393";
  mag["module"] = "CJMCU-90393";
  mag["ok"] = mg["ok"] | false;
  mag["status"] = mg["st"] | "pico2_not_seen";
  mag["calibrated"] = mg["cal"] | false;
  mag["used_for_heading"] = false;
  mag["used_for_control"] = false;
  mag["age_ms"] = mg["age"] | 0;
  mag["read_errors"] = mg["err"] | 0;
  if (!mg["x"].isNull()) {
    mag["x_uT"] = mg["x"];
    mag["y_uT"] = mg["y"];
    mag["z_uT"] = mg["z"];
    mag["magnitude_uT"] = mg["mag"];
    mag["temperature_c"] = mg["tmp"];
  } else {
    mag["x_uT"].set(nullptr);
    mag["y_uT"].set(nullptr);
    mag["z_uT"].set(nullptr);
    mag["magnitude_uT"].set(nullptr);
    mag["temperature_c"].set(nullptr);
  }
}

}  // namespace

void GatewayRouter::resetStats() {
  stats_ = GatewayRouterStats{};
}

void GatewayRouter::noteForwardedFromLora() { ++stats_.forwarded_from_lora_count; }

bool GatewayRouter::isForbiddenControlType(const char* type) const {
  if (!type || !type[0]) return false;
  static const char* kForbidden[] = {
      "manual_control", "mc",          "throttle",      "steering",     "arm",
      "motor",          "servo",       "speed_command", "direct_drive", "stop",
      "stop_control",   "route_execute", "mission_start", "swarm_execute", nullptr};
  for (const char** p = kForbidden; *p; ++p) {
    if (strEqI(type, *p)) return true;
  }
  return false;
}

bool GatewayRouter::isAllowedNsuType(const char* type) const {
  if (!type || !type[0]) return false;
  static const char* kAllowed[] = {"ping",
                                   "request_status",
                                   "request_passport",
                                   "request_control_block_inventory",
                                   "request_control_status",
                                   "provision_vehicle_identity",
                                   "raw_test",
                                   "range_test_start",
                                   "range_test_stop",
                                   "range_test_reset",
                                   "command_mock",
                                   "swarm_task_mock",
                                   "swarm_task",
                                   nullptr};
  for (const char** p = kAllowed; *p; ++p) {
    if (strEqI(type, *p)) return true;
  }
  return false;
}

bool GatewayRouter::shouldForwardLoraType(const char* type) const {
  if (!type || !type[0]) return false;
  return typeIs(type, "veh_hb", "vehicle_heartbeat") || typeIs(type, "status", "vehicle_status") ||
         typeIs(type, "v_st", "vehicle_status") || typeIs(type, "passport", "passport_snapshot") ||
         typeIs(type, "id_unk", "device_identity_unknown") ||
         typeIs(type, "id_ack", "vehicle_identity_ack") ||
         typeIs(type, "cbi", "control_block_inventory") ||
         typeIs(type, "cst", "control_status_snapshot") ||
         typeIs(type, "pong", nullptr) || typeIs(type, "ack", nullptr) ||
         typeIs(type, "raw", "raw_test") || typeIs(type, "rng_ack", nullptr);
}

bool GatewayRouter::normalizeNsuMessage(const JsonDocument& in, JsonDocument& out,
                                         String& error) const {
  error = "";
  out.clear();
  out["v"] = in["v"] | 1;
  const char* src = getStr(in, "src", "source");
  const char* dst = getStr(in, "dst", "target");
  const char* type = getStr(in, "t", "type");
  const char* mid = getStr(in, "mid", "message_id");
  if (!type[0]) {
    error = "missing_type";
    return false;
  }
  out["src"] = src[0] ? src : "nsu";
  out["dst"] = dst;
  out["t"] = type;
  out["mid"] = mid[0] ? mid : String("nsu-") + String(millis());
  out["ts"] = protocolGetTs(in);
  JsonVariantConst p_in = in["p"];
  if (!p_in.isNull()) {
    out["p"].set(p_in);
  } else {
    JsonVariantConst payload_in = in["payload"];
    if (!payload_in.isNull()) {
      out["p"].set(payload_in);
    } else {
      out["p"].to<JsonObject>();
    }
  }
  if (in["link"].is<const char*>()) out["link"] = in["link"];
  if (in["link_policy"].is<const char*>()) out["link_policy"] = in["link_policy"];
  return true;
}

bool GatewayRouter::resolveTarget(const char* dst, String& target_out, String& reason) const {
  if (!dst || !dst[0]) {
    reason = "unknown_target";
    return false;
  }
  if (strcasecmp(dst, "fleet") == 0) {
    if (config_.selected_vehicle_id.length() > 0) {
      target_out = config_.selected_vehicle_id;
      return true;
    }
    reason = "unknown_target";
    return false;
  }
  if (startsWithI(dst, "swarm")) {
    target_out = dst;
    return true;
  }
  target_out = dst;
  return true;
}

bool GatewayRouter::buildLoraFromNsu(const JsonDocument& nsu_msg, JsonDocument& lora_out,
                                      String& reason) const {
  reason = "";
  lora_out.clear();
  const char* type = nsu_msg["t"] | "";
  const char* dst = nsu_msg["dst"] | "";
  const char* mid = nsu_msg["mid"] | "";
  String target;
  if (!resolveTarget(dst, target, reason)) return false;

  if (startsWithI(dst, "swarm")) {
    return true;
  }

  if (strcasecmp(type, "ping") == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = "ping";
    lora_out["mid"] = String("tx-ping-") + String(millis());
    lora_out["ts"] = millis();
    lora_out["from"] = config_.tx_id;
    lora_out["to"] = target;
    lora_out["nsu_mid"] = mid;
    return true;
  }

  if (strcasecmp(type, "raw_test") == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = "raw";
    lora_out["mid"] = String("tx-raw-") + String(millis());
    lora_out["ts"] = millis();
    lora_out["from"] = config_.tx_id;
    if (target.length() > 0) lora_out["to"] = target;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    lora_out["txt"] = p["txt"] | "NSU_RAW_TEST";
    return true;
  }

  if (strcasecmp(type, "request_passport") == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = "req_pp";
    lora_out["mid"] = String("pp-") + String(millis());
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    const char* hid = p["hardware_uid"] | "";
    if (hid[0]) lora_out["hid"] = hid;
    return true;
  }

  if (strcasecmp(type, "request_status") == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = "req_st";
    lora_out["mid"] = String(millis() % 100000);
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    const char* hid = p["hardware_uid"] | "";
    if (hid[0]) lora_out["hid"] = hid;
    return true;
  }

  if (strcasecmp(type, "request_control_block_inventory") == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = "req_cbi";
    lora_out["mid"] = String("cbi-") + String(millis());
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    const char* hid = p["hardware_uid"] | "";
    if (hid[0]) lora_out["hid"] = hid;
    return true;
  }

  if (strcasecmp(type, "request_control_status") == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = "req_cst";
    lora_out["mid"] = String("cst-") + String(millis());
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    const char* hid = p["hardware_uid"] | "";
    if (hid[0]) lora_out["hid"] = hid;
    return true;
  }

  if (strcasecmp(type, "provision_vehicle_identity") == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = "prov_id";
    lora_out["mid"] = String("id-") + String(millis());
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    lora_out["hid"] = p["hardware_uid"] | "";
    lora_out["vid"] = p["vehicle_id"] | "";
    const char* dn = p["display_name"] | "";
    if (dn[0]) lora_out["dn"] = dn;
    if (p["operator_override"] | false) lora_out["ovr"] = 1;
    return true;
  }

  if (strcasecmp(type, "command_mock") == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = type;
    lora_out["mid"] = String(millis() % 100000);
    lora_out["from"] = config_.tx_id;
    lora_out["to"] = target;
    if (!nsu_msg["p"].isNull()) lora_out["p"].set(nsu_msg["p"]);
    return true;
  }

  reason = "invalid_type";
  return false;
}

bool GatewayRouter::routeNsuToLora(const JsonDocument& nsu_msg, String& reason, String& ack_mid) {
  reason = "";
  ack_mid = nsu_msg["mid"] | "";
  if (!config_.enabled) {
    reason = "gateway_disabled";
    return false;
  }

  const char* type = nsu_msg["t"] | "";
  const char* dst = nsu_msg["dst"] | "";

  if (isForbiddenControlType(type)) {
    ++stats_.rejected_control_count;
    reason = "control_disabled";
    stats_.last_route_error = reason;
    if (hooks_.log_warn) hooks_.log_warn("nsu", "control_rejected");
    return false;
  }

  if (!isAllowedNsuType(type)) {
    reason = "invalid_type";
    stats_.last_route_error = reason;
    return false;
  }

  if (strcasecmp(type, "range_test_start") == 0) {
    if (!hooks_.start_range_test) {
      reason = "range_test_unavailable";
      return false;
    }
    if (!hooks_.start_range_test(reason)) return false;
    ++stats_.routed_to_lora_count;
    return true;
  }
  if (strcasecmp(type, "range_test_stop") == 0) {
    if (hooks_.stop_range_test) hooks_.stop_range_test();
    ++stats_.routed_to_lora_count;
    return true;
  }
  if (strcasecmp(type, "range_test_reset") == 0) {
    if (hooks_.reset_range_test) hooks_.reset_range_test();
    ++stats_.routed_to_lora_count;
    return true;
  }

  if (startsWithI(dst, "swarm") || strcasecmp(type, "swarm_task_mock") == 0 ||
      strcasecmp(type, "swarm_task") == 0) {
    ++stats_.routed_to_lora_count;
    if (hooks_.log_info) hooks_.log_info("nsu", "swarm_route_mock");
    return true;
  }

  JsonDocument lora_doc;
  if (!buildLoraFromNsu(nsu_msg, lora_doc, reason)) {
    stats_.last_route_error = reason;
    return false;
  }

  if (!hooks_.enqueue_lora) {
    reason = "enqueue_unavailable";
    return false;
  }

  String err;
  const char* lora_type = lora_doc["t"] | type;
  if (!hooks_.enqueue_lora(lora_doc, lora_type, err)) {
    reason = err.length() > 0 ? err : "send_failed";
    stats_.last_route_error = reason;
    return false;
  }

  ++stats_.routed_to_lora_count;
  stats_.last_route_error = "";
  if (hooks_.log_info) hooks_.log_info("nsu", type);
  return true;
}

bool GatewayRouter::buildNsuFromLora(const JsonDocument& lora_msg, const char* type,
                                      const int rssi, const float snr,
                                      JsonDocument& out) const {
  out.clear();
  out["v"] = 1;
  out["dst"] = "nsu";
  out["ts"] = millis();

  if (typeIs(type, "veh_hb", "vehicle_heartbeat")) {
    const String vid = lora_msg["vid"] | lora_msg["vehicle_id"] | "";
    const String nid = lora_msg["nid"] | lora_msg["node_id"] | "";
    out["src"] = "tx";
    out["t"] = "vehicle_seen";
    out["mid"] = String("tx-veh-") + String(millis());
    JsonObject p = out["p"].to<JsonObject>();
    p["vehicle_id"] = vid;
    p["node_id"] = nid;
    p["hardware_uid"] = lora_msg["hid"] | lora_msg["hardware_uid"] | "";
    p["identity_state"] = lora_msg["ids"] | lora_msg["identity_state"] | "";
    p["rssi"] = rssi;
    p["snr"] = snr;
    p["last_seen_ms"] = millis();
    p["seq"] = protocolGetSeq(lora_msg);
    return true;
  }

  if (typeIs(type, "pong", nullptr)) {
    out["src"] = "tx";
    out["t"] = "pong";
    out["mid"] = lora_msg["mid"].is<const char*>()
                     ? String(lora_msg["mid"].as<const char*>())
                     : String("boat-pong-") + String(millis());
    out["ack"] = lora_msg["reply_to"] | lora_msg["ack"] | lora_msg["nsu_mid"] | "";
    JsonObject p = out["p"].to<JsonObject>();
    p["vehicle_id"] = lora_msg["vid"] | lora_msg["vehicle_id"] | lora_msg["from"] | "BOAT-001";
    return true;
  }

  if (typeIs(type, "ack", nullptr)) {
    out["src"] = lora_msg["from"] | config_.tx_id;
    out["t"] = "command_ack";
    out["mid"] = lora_msg["mid"].is<const char*>()
                     ? String(lora_msg["mid"].as<const char*>())
                     : String("tx-ack-") + String(millis());
    out["ack"] = lora_msg["ack"] | "";
    out["ok"] = lora_msg["ok"] | true;
    out["p"].to<JsonObject>();
    return true;
  }

  if (typeIs(type, "raw", "raw_test")) {
    out["src"] = "tx";
    out["t"] = "raw_test";
    out["mid"] = String("tx-raw-rx-") + String(millis());
    JsonObject p = out["p"].to<JsonObject>();
    p["txt"] = lora_msg["txt"] | "";
    p["rssi"] = rssi;
    p["snr"] = snr;
    return true;
  }

  if (typeIs(type, "rng_ack", nullptr)) {
    out["src"] = "tx";
    out["t"] = "range_test";
    out["mid"] = String("tx-rng-rx-") + String(millis());
    JsonObject p = out["p"].to<JsonObject>();
    p["seq"] = lora_msg["seq"] | 0;
    p["rssi"] = lora_msg["rssi"] | rssi;
    p["snr"] = lora_msg["snr"] | snr;
    return true;
  }

  if (typeIs(type, "status", "vehicle_status") || typeIs(type, "v_st", nullptr)) {
    out["src"] = lora_msg["vid"] | lora_msg["src"] | "unknown";
    out["t"] = "vehicle_status";
    out["mid"] = String("tx-status-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    JsonObject p = out["p"].to<JsonObject>();
    if (lora_msg["p"].is<JsonObjectConst>()) {
      p.set(lora_msg["p"]);
    } else {
      p["vehicle_id"] = lora_msg["vid"] | nullptr;
      p["hardware_uid"] = lora_msg["hid"] | "";
      p["identity_state"] = lora_msg["ids"] | "";
      p["flight_controller_detected"] = lora_msg["fc"] | false;
    }
    if (lora_msg["gu"].is<JsonObjectConst>()) {
      applyGpsVehicleStatusFromCompact(p, lora_msg["gu"].as<JsonObjectConst>());
    }
    if (lora_msg["mg"].is<JsonObjectConst>()) {
      applyMagVehicleStatusFromCompact(p, lora_msg["mg"].as<JsonObjectConst>());
    }
    return true;
  }

  if (typeIs(type, "passport", "passport_snapshot")) {
    out["src"] = lora_msg["vid"] | lora_msg["src"] | "unknown";
    out["t"] = "passport_snapshot";
    out["mid"] = String("tx-passport-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    if (lora_msg["p"].is<JsonObjectConst>()) {
      out["p"].set(lora_msg["p"]);
    } else {
      JsonObject p = out["p"].to<JsonObject>();
      p["schema_version"] = lora_msg["sch"] | 1;
      p["hardware_uid"] = lora_msg["hid"] | "";
      p["identity_state"] = lora_msg["ids"] | "UNASSIGNED";
      if (lora_msg["vid"].is<const char*>() && lora_msg["vid"].as<const char*>()[0]) {
        p["vehicle_id"] = lora_msg["vid"];
      } else {
        p["vehicle_id"].set(nullptr);
      }
      p["vehicle_type"] = "boat";
      JsonObject cap = p["capabilities"].to<JsonObject>();
      cap["passport"] = true;
      cap["identity_provisioning"] = true;
      cap["manual_control"] = false;
      JsonObject safety = p["safety"].to<JsonObject>();
      safety["control_allowed"] = false;
      safety["manual_control_allowed"] = false;
      const bool fc = lora_msg["fc"] | false;
      if (fc) {
        JsonObject ctrl = p["controller"].to<JsonObject>();
        ctrl["flight_controller_detected"] = true;
        ctrl["flight_controller_type"] = "ArduPilot";
      }
      if (!lora_msg["bat"].isNull()) p["battery_voltage_v"] = lora_msg["bat"];
      if (!lora_msg["gps"].isNull()) p["gps_fix_type"] = lora_msg["gps"];
      if (!lora_msg["sats"].isNull()) p["gps_sats"] = lora_msg["sats"];
      if (lora_msg["gu"].is<JsonObjectConst>()) {
        applyGpsPassportFromCompact(p, lora_msg["gu"].as<JsonObjectConst>());
      }
      if (lora_msg["mg"].is<JsonObjectConst>()) {
        applyMagPassportFromCompact(p, lora_msg["mg"].as<JsonObjectConst>());
      }
    }
    return true;
  }

  if (typeIs(type, "cbi", "control_block_inventory")) {
    out["src"] = lora_msg["vid"] | lora_msg["src"] | "unknown";
    out["t"] = "control_block_inventory";
    out["mid"] = String("tx-cbi-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    if (lora_msg["p"].is<JsonObjectConst>()) {
      out["p"].set(lora_msg["p"]);
    } else {
      JsonObject p = out["p"].to<JsonObject>();
      p["control_enabled"] = false;
      p["hardware_uid"] = lora_msg["hid"] | "";
      if (lora_msg["vid"].is<const char*>() && lora_msg["vid"].as<const char*>()[0]) {
        p["vehicle_id"] = lora_msg["vid"];
      } else {
        p["vehicle_id"].set(nullptr);
      }
      p["schema_version"] = 1;
    }
    return true;
  }

  if (typeIs(type, "cst", "control_status_snapshot")) {
    out["src"] = lora_msg["vid"] | lora_msg["src"] | "unknown";
    out["t"] = "control_status_snapshot";
    out["mid"] = String("tx-cst-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    if (lora_msg["p"].is<JsonObjectConst>()) {
      out["p"].set(lora_msg["p"]);
    } else {
      JsonObject p = out["p"].to<JsonObject>();
      p["control_enabled"] = false;
      p["hardware_uid"] = lora_msg["hid"] | "";
      p["control_owner"] = "NONE";
    }
    return true;
  }

  if (typeIs(type, "id_unk", "device_identity_unknown")) {
    out["src"] = "unknown";
    out["t"] = "device_identity_unknown";
    out["mid"] = String("tx-unknown-") + String(millis());
    if (lora_msg["p"].is<JsonObjectConst>()) {
      out["p"].set(lora_msg["p"]);
    } else {
      JsonObject p = out["p"].to<JsonObject>();
      p["hardware_uid"] = lora_msg["hid"] | "";
      p["identity_state"] = "UNASSIGNED";
      p["vehicle_type"] = "boat";
      p["supports_passport"] = true;
      p["supports_identity_provisioning"] = true;
      p["flight_controller_detected"] = lora_msg["fc"] | false;
    }
    return true;
  }

  if (typeIs(type, "id_ack", "vehicle_identity_ack")) {
    out["src"] = lora_msg["vid"] | lora_msg["src"] | "unknown";
    out["t"] = "vehicle_identity_ack";
    out["mid"] = String("tx-id-ack-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    out["ok"] = lora_msg["ok"] | false;
    if (lora_msg["rsn"].is<const char*>()) out["reason"] = lora_msg["rsn"];
    else if (lora_msg["reason"].is<const char*>()) out["reason"] = lora_msg["reason"];
    JsonObject p = out["p"].to<JsonObject>();
    if (lora_msg["p"].is<JsonObjectConst>()) {
      p.set(lora_msg["p"]);
    } else {
      p["vehicle_id"] = lora_msg["vid"] | nullptr;
      p["hardware_uid"] = lora_msg["hid"] | "";
      p["identity_state"] = lora_msg["ids"] | "";
      p["persisted"] = lora_msg["per"] | false;
    }
    return true;
  }

  return false;
}
