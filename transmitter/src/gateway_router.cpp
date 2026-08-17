#include "gateway_router.h"

#include "m19_loopback.h"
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

void GatewayRouter::noteForwardedFromLora(const char* type) {
  ++stats_.forwarded_from_lora_count;
  if (typeIs(type, "ng", nullptr)) ++stats_.nav_gps_forwarded_count;
  else if (typeIs(type, "ni", nullptr)) ++stats_.nav_imu_forwarded_count;
  else if (typeIs(type, "nav_snap", "navigation_snapshot"))
    ++stats_.nav_full_forwarded_count;
}

void GatewayRouter::noteNavRx(const char* type) {
  if (typeIs(type, "ng", nullptr)) ++stats_.nav_gps_rx_count;
  else if (typeIs(type, "ni", nullptr)) ++stats_.nav_imu_rx_count;
}

void GatewayRouter::noteNavDrop(const char* type, const char* reason) {
  const bool is_nav = typeIs(type, "ng", nullptr) || typeIs(type, "ni", nullptr) ||
                      typeIs(type, "nav_snap", "navigation_snapshot");
  if (!is_nav) return;
  stats_.last_nav_drop_reason = reason ? reason : "unknown";
  if (reason && strstr(reason, "too_large")) ++stats_.nav_drop_payload_too_large;
  else if (reason && strstr(reason, "not_allowed")) ++stats_.nav_drop_unknown_kind;
}

bool GatewayRouter::isForbiddenControlType(const char* type) const {
  if (!type || !type[0]) return false;
  static const char* kForbidden[] = {
      "manual_control", "mc",          "throttle",      "steering",     "arm",
      "disarm",         "motor",       "servo",         "speed_command", "direct_drive",
      "stop",           "stop_control", "route_execute", "mission_start", "swarm_execute",
      "rc_override",    "set_servo",   "command_long",  "raw_mavlink",  "raw_command",
      "mavlink_raw",    "sysid_rewrite", "mode_change",  "param_set_raw", nullptr};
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
                                   "ardu_param_set_guarded_request",
                                   "request_ardu_status",
                                   "request_ardu_params",
                                   "set_tlm",
                                   nullptr};
  for (const char** p = kAllowed; *p; ++p) {
    if (strEqI(type, *p)) return true;
  }
  // M19.0 SAFE loopback only — never motor/servo/PWM.
  if (kM19LoopbackEnabled &&
      (strEqI(type, kNsuControlLoopbackPing) || strEqI(type, kNsuControlLoopbackIntentEcho) ||
       strEqI(type, kNsuControlNeutralEcho) || strEqI(type, kNsuControlLoopbackSoakBegin) ||
       strEqI(type, kNsuControlLoopbackSoakEnd))) {
    return true;
  }
  return false;
}

bool GatewayRouter::shouldForwardLoraType(const char* type) const {
  if (!type || !type[0]) return false;
  return typeIs(type, "veh_hb", "vehicle_heartbeat") || typeIs(type, "status", "vehicle_status") ||
         typeIs(type, "v_st", "vehicle_status") || typeIs(type, "passport", "passport_snapshot") ||
         typeIs(type, "ng", nullptr) || typeIs(type, "ni", nullptr) ||
         typeIs(type, "nav_snap", "navigation_snapshot") ||
         typeIs(type, "fc_snap", "flight_controller_snapshot") ||
         typeIs(type, "vt", "vesc_telemetry") ||
         typeIs(type, "peri_snap", "peripherals_snapshot") ||
         typeIs(type, "bat_snap", "battery_snapshot") ||
         typeIs(type, "lq_snap", "link_quality_snapshot") ||
         typeIs(type, "id_unk", "device_identity_unknown") ||
         typeIs(type, "id_ack", "vehicle_identity_ack") ||
         typeIs(type, "cbi", "control_block_inventory") ||
         typeIs(type, "cst", "control_status_snapshot") ||
         typeIs(type, "ardu_status_snapshot", "ardu_status") ||
         typeIs(type, "ardu_param_snapshot", "ardu_params") ||
         typeIs(type, "ardu_param_chunk", "ardu_pc") ||
         typeIs(type, "ardu_param_snapshot_complete", "ardu_psc") ||
         typeIs(type, "ardu_param_set_ack", "ardu_ack") ||
         typeIs(type, "pong", nullptr) || typeIs(type, "ack", nullptr) ||
         typeIs(type, "tlm_ack", nullptr) ||
         typeIs(type, "raw", "raw_test") || typeIs(type, "rng_ack", nullptr) ||
         (kM19LoopbackEnabled &&
          (typeIs(type, kLoraLoopbackPong, kNsuControlLoopbackPong) ||
           typeIs(type, kLoraLoopbackIntentAck, kNsuControlLoopbackIntentEcho) ||
           typeIs(type, kLoraLoopbackNeutralAck, kNsuControlNeutralEcho)));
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
  if (strcasecmp(type, "set_tlm") == 0) {
    // Station→Commander preference: allow dst=tx/fleet without selected vehicle.
    if (!dst[0] || strcasecmp(dst, "tx") == 0 || strcasecmp(dst, "fleet") == 0) {
      if (config_.selected_vehicle_id.length() > 0) {
        target = config_.selected_vehicle_id;
      } else {
        target = "fleet";
      }
    } else if (!resolveTarget(dst, target, reason)) {
      return false;
    }
  } else if (!resolveTarget(dst, target, reason)) {
    return false;
  }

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
    // M18: commander requires operator_confirmed / oc for provision.
    if (p["operator_confirmed"] | false) lora_out["oc"] = 1;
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

  if (strcasecmp(type, "set_tlm") == 0) {
    // Station preference → Commander. dst tx/fleet resolves to selected vehicle or fleet.
    String to = target;
    if (strcasecmp(to.c_str(), "tx") == 0 || strcasecmp(to.c_str(), "fleet") == 0) {
      if (config_.selected_vehicle_id.length() > 0) {
        to = config_.selected_vehicle_id;
      } else {
        to = "fleet";
      }
    }
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    const char* ratio = p["tlm_ratio"] | p["ratio"] | "";
    lora_out["v"] = 1;
    lora_out["t"] = "set_tlm";
    lora_out["mid"] = String("tlm-") + String(millis());
    lora_out["from"] = config_.tx_id;
    lora_out["to"] = to;
    lora_out["ack"] = mid;
    lora_out["tr"] = ratio;
    lora_out["tlm_ratio"] = ratio;
    return true;
  }

  // M19.0 SAFE loopback — forward on LoRa lb_* path only; never mc/motor/servo/PWM.
  // Keep LoRa payload compact (<= kMaxLoraPacketBytes).
  if (kM19LoopbackEnabled && strcasecmp(type, kNsuControlLoopbackPing) == 0) {
    // R4 ultra-compact ping: seq / short tr / attempt / po=0 only in p.
    lora_out["v"] = 1;
    lora_out["t"] = kLoraLoopbackPing;
    lora_out["mid"] = String("tp") + String(millis() % 1000000);
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    JsonObject lp = lora_out["p"].to<JsonObject>();
    if (!p.isNull() && !p["seq"].isNull()) lp["seq"] = p["seq"];
    if (!p.isNull()) {
      if (!p["tr"].isNull()) {
        lp["tr"] = p["tr"];
      } else if (!p["trace_id"].isNull()) {
        const char* tr = p["trace_id"];
        // Keep short trace (last 6 chars) on air.
        const size_t n = strlen(tr);
        if (n > 6) lp["tr"] = (tr + (n - 6));
        else if (n > 0) lp["tr"] = tr;
      }
      if (!p["attempt"].isNull()) lp["a"] = p["attempt"];
      else if (!p["a"].isNull()) lp["a"] = p["a"];
    }
    lp["po"] = 0;
    return true;
  }
  if (kM19LoopbackEnabled && strcasecmp(type, kNsuControlLoopbackIntentEcho) == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = kLoraLoopbackIntent;
    lora_out["mid"] = String("ti") + String(millis() % 1000000);
    lora_out["from"] = config_.tx_id;
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    JsonObject lp = lora_out["p"].to<JsonObject>();
    if (!p.isNull()) {
      if (!p["axis_primary"].isNull()) lp["ap"] = p["axis_primary"];
      if (!p["axis_secondary"].isNull()) lp["as"] = p["axis_secondary"];
      if (!p["seq"].isNull()) lp["seq"] = p["seq"];
      if (!p["trace_id"].isNull()) lp["tr"] = p["trace_id"];
    }
    return true;
  }
  if (kM19LoopbackEnabled && strcasecmp(type, kNsuControlNeutralEcho) == 0) {
    lora_out["v"] = 1;
    lora_out["t"] = kLoraLoopbackNeutral;
    lora_out["mid"] = String("tn") + String(millis() % 1000000);
    lora_out["from"] = config_.tx_id;
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObject lp = lora_out["p"].to<JsonObject>();
    lp["n"] = 1;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    if (!p.isNull() && !p["seq"].isNull()) lp["seq"] = p["seq"];
    if (!p.isNull() && !p["trace_id"].isNull()) lp["tr"] = p["trace_id"];
    return true;
  }
  // M19.1 limited bench — forward typed bench_* (never motor/servo/PWM/RC).
  if (kM19LoopbackEnabled &&
      (strcasecmp(type, kNsuBenchOutputEnable) == 0 || strcasecmp(type, kNsuBenchOutputDisable) == 0 ||
       strcasecmp(type, kNsuBenchNeutral) == 0 || strcasecmp(type, kNsuBenchSteeringTest) == 0 ||
       strcasecmp(type, kNsuBenchOutputStatus) == 0)) {
    lora_out["v"] = 1;
    lora_out["t"] = type;
    lora_out["mid"] = String("tb") + String(millis() % 1000000);
    lora_out["from"] = config_.tx_id;
    lora_out["to"] = target;
    lora_out["ack"] = mid;
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    JsonObject lp = lora_out["p"].to<JsonObject>();
    if (!p.isNull()) {
      if (!p["seq"].isNull()) lp["seq"] = p["seq"];
      if (!p["steering_percent"].isNull()) lp["steering_percent"] = p["steering_percent"];
      lp["throttle_percent"] = 0;
      if (!p["vehicle_id"].isNull()) lp["vehicle_id"] = p["vehicle_id"];
      if (!p["session_id"].isNull()) lp["session_id"] = p["session_id"];
    }
    lp["limited"] = true;
    lp["physical_output"] = "limited_bench";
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

  // Guarded ARDU param set: require safe_config + bench + operator_confirmed in payload.
  if (strEqI(type, "ardu_param_set_guarded_request")) {
    JsonObjectConst p = nsu_msg["p"].as<JsonObjectConst>();
    const char* pname = p["param_name"] | p["name"] | p["id"] | "";
    const bool bench = p["bench_mode"] | false;
    const bool confirmed = p["operator_confirmed"] | false;
    const char* safety = p["safety_class"] | "";
    auto startsWithI = [](const char* s, const char* prefix) -> bool {
      if (!s || !prefix) return false;
      while (*prefix) {
        char a = *s;
        char b = *prefix;
        if (a >= 'a' && a <= 'z') a = static_cast<char>(a - 32);
        if (b >= 'a' && b <= 'z') b = static_cast<char>(b - 32);
        if (!*s || a != b) return false;
        ++s;
        ++prefix;
      }
      return true;
    };
    auto blockedPrefix = [&](const char* id) -> bool {
      return startsWithI(id, "SERVO") || startsWithI(id, "RC") || startsWithI(id, "MOT") ||
             startsWithI(id, "PWM") || startsWithI(id, "THR") || startsWithI(id, "ARM") ||
             startsWithI(id, "EKF") || startsWithI(id, "FS_") || startsWithI(id, "FAILSAFE") ||
             startsWithI(id, "MODE") || startsWithI(id, "DISARM") || startsWithI(id, "OUTPUT");
    };
    if (!bench) {
      ++stats_.rejected_control_count;
      reason = "bench_mode_required";
      stats_.last_route_error = reason;
      if (hooks_.log_warn) hooks_.log_warn("nsu_drop", "ardu_guarded_bench");
      return false;
    }
    if (!confirmed) {
      ++stats_.rejected_control_count;
      reason = "operator_confirmation_required";
      stats_.last_route_error = reason;
      if (hooks_.log_warn) hooks_.log_warn("nsu_drop", "ardu_guarded_confirm");
      return false;
    }
    if (!pname[0] || blockedPrefix(pname) ||
        (safety[0] && strcasecmp(safety, "safe_config") != 0)) {
      ++stats_.rejected_control_count;
      reason = "safety_class_blocked";
      stats_.last_route_error = reason;
      if (hooks_.log_warn) hooks_.log_warn("nsu_drop", "ardu_guarded_unsafe");
      return false;
    }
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
    const String nid = lora_msg["cid"] | lora_msg["nid"] | lora_msg["node_id"] | "";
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
    p["commander_id"] = nid;
    p["commander_uptime_ms"] = lora_msg["up"] | lora_msg["ts"] | 0;
    p["fc_state"] = lora_msg["fc"] | false;
    p["physical_output"] = lora_msg["po"] | false;
    p["fault_flags"] = lora_msg["flt"] | 0;
    if (lora_msg["n"].is<JsonObjectConst>()) {
      p["compact_nav"].set(lora_msg["n"]);
    }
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

  if (typeIs(type, "tlm_ack", nullptr)) {
    out["src"] = lora_msg["vid"] | lora_msg["from"] | config_.tx_id;
    out["t"] = "tlm_ack";
    out["mid"] = lora_msg["mid"].is<const char*>()
                     ? String(lora_msg["mid"].as<const char*>())
                     : String("tx-tlm-ack-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    out["ok"] = lora_msg["ok"] | false;
    if (lora_msg["rsn"].is<const char*>()) out["reason"] = lora_msg["rsn"];
    JsonObject p = out["p"].to<JsonObject>();
    p["tlm_ratio"] = lora_msg["tr"] | lora_msg["tlm_ratio"] | "";
    p["vehicle_id"] = lora_msg["vid"] | nullptr;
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
      p["schema_version"] = 1;
      p["vehicle_id"] = lora_msg["vid"] | nullptr;
      p["hardware_uid"] = lora_msg["hid"] | "";
      p["identity_state"] = lora_msg["ids"] | "";
      p["flight_controller_detected"] = lora_msg["fc"] | false;
      p["online_state"] = lora_msg["online"] | true;
      if (!lora_msg["up"].isNull()) p["uptime_ms"] = lora_msg["up"];
      if (!lora_msg["sysid"].isNull()) p["mavlink_system_id"] = lora_msg["sysid"];
      if (!lora_msg["mode"].isNull()) p["mode"] = lora_msg["mode"];
      if (!lora_msg["arm"].isNull()) p["armed"] = lora_msg["arm"];
      if (!lora_msg["bat"].isNull()) p["battery_voltage"] = lora_msg["bat"];
      if (!lora_msg["cur"].isNull()) p["battery_current"] = lora_msg["cur"];
      if (!lora_msg["pct"].isNull()) p["battery_percent"] = lora_msg["pct"];
    }
    p["rssi"] = lora_msg["rssi"] | rssi;
    p["snr"] = lora_msg["snr"] | snr;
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

  if (typeIs(type, "ng", nullptr)) {
    const char* vid = lora_msg["vid"] | "";
    const char* hid = lora_msg["hid"] | "";
    if (vid[0] && strcasecmp(vid, "unknown") != 0) out["src"] = vid;
    else if (hid[0] && strcasecmp(hid, "unknown") != 0) out["src"] = hid;
    else out["src"] = "commander";
    out["t"] = "ng";
    out["mid"] = String("tx-ng-") + String(millis());
    JsonObject p = out["p"].to<JsonObject>();
    p["schema_version"] = 1;
    p["t"] = "ng";
    p["packet_kind"] = "gps_compact";
    p["source"] = lora_msg["src"] | "unknown";
    const bool has_fix =
        lora_msg["f"].isNull() ? (lora_msg["fx"] | false) : (lora_msg["f"] | false);
    p["has_fix"] = has_fix;
    p["fix"] = has_fix ? 1 : 0;
    if (!lora_msg["fix"].isNull()) p["gps_fix_type"] = lora_msg["fix"];
    if (!lora_msg["sats"].isNull()) {
      p["sats"] = lora_msg["sats"];
      p["sat"] = lora_msg["sats"];
    }
    if (!lora_msg["q"].isNull()) {
      p["sequence"] = lora_msg["q"];
      p["seq"] = lora_msg["q"];
    }
    if (!lora_msg["u"].isNull()) p["source_uptime_ms"] = lora_msg["u"];
    if (!lora_msg["a"].isNull()) {
      p["age_ms"] = lora_msg["a"];
      p["age"] = lora_msg["a"];
    }
    const bool has_coordinates = !lora_msg["lat"].isNull() && !lora_msg["lon"].isNull();
    const double latitude = lora_msg["lat"] | 0.0;
    const double longitude = lora_msg["lon"] | 0.0;
    if (has_fix && has_coordinates && (latitude != 0.0 || longitude != 0.0)) {
      p["latitude"] = latitude;
      p["longitude"] = longitude;
      p["lat"] = latitude;
      p["lon"] = longitude;
    }
    p["partial"] = true;
    if (hid[0] && strcasecmp(hid, "unknown") != 0) {
      p["hardware_uid"] = hid;
      out["hid"] = hid;
    }
    if (vid[0] && strcasecmp(vid, "unknown") != 0) {
      p["vehicle_id"] = vid;
      out["vid"] = vid;
    }
    p["rssi"] = rssi;
    p["snr"] = snr;
    return true;
  }

  if (typeIs(type, "ni", nullptr)) {
    const char* vid = lora_msg["vid"] | "";
    const char* hid = lora_msg["hid"] | "";
    if (vid[0] && strcasecmp(vid, "unknown") != 0) out["src"] = vid;
    else if (hid[0] && strcasecmp(hid, "unknown") != 0) out["src"] = hid;
    else out["src"] = "commander";
    out["t"] = "ni";
    out["mid"] = String("tx-ni-") + String(millis());
    JsonObject p = out["p"].to<JsonObject>();
    p["schema_version"] = 1;
    p["t"] = "ni";
    p["packet_kind"] = "imu_compact";
    p["source"] = "navbus";
    p["partial"] = true;
    if (!lora_msg["a"].isNull()) {
      p["age_ms"] = lora_msg["a"];
      p["age"] = lora_msg["a"];
    }
    JsonObject imu = p["imu"].to<JsonObject>();
    const bool imu_ok = lora_msg["ok"] | false;
    p["imu_ok"] = imu_ok;
    imu["ok"] = imu_ok;
    if (imu_ok) {
      if (!lora_msg["r"].isNull()) {
        imu["roll_deg"] = lora_msg["r"];
        p["r"] = lora_msg["r"];
        p["roll"] = lora_msg["r"];
      }
      if (!lora_msg["p"].isNull()) {
        imu["pitch_deg"] = lora_msg["p"];
        p["p"] = lora_msg["p"];
        p["pitch"] = lora_msg["p"];
      }
      if (!lora_msg["y"].isNull()) {
        imu["yaw_deg"] = lora_msg["y"];
        p["y"] = lora_msg["y"];
        p["yaw"] = lora_msg["y"];
      }
    }
    if (hid[0] && strcasecmp(hid, "unknown") != 0) {
      p["hardware_uid"] = hid;
      out["hid"] = hid;
    }
    if (vid[0] && strcasecmp(vid, "unknown") != 0) {
      p["vehicle_id"] = vid;
      out["vid"] = vid;
    }
    p["rssi"] = rssi;
    p["snr"] = snr;
    return true;
  }

  if (typeIs(type, "nav_snap", "navigation_snapshot")) {
    // Prefer formal vehicle_id; never publish src="unknown" as identity.
    const char* vid = lora_msg["vid"] | "";
    const char* hid = lora_msg["hid"] | "";
    if (vid[0] && strcasecmp(vid, "unknown") != 0) {
      out["src"] = vid;
    } else if (hid[0] && strcasecmp(hid, "unknown") != 0) {
      out["src"] = hid;
    } else {
      out["src"] = "commander";
    }
    out["t"] = "navigation_snapshot";
    out["mid"] = String("tx-nav-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    JsonObject p = out["p"].to<JsonObject>();
    if (lora_msg["p"].is<JsonObjectConst>()) {
      p.set(lora_msg["p"]);
    } else {
      p["schema_version"] = 1;
      if (hid[0] && strcasecmp(hid, "unknown") != 0) p["hardware_uid"] = hid;
      if (vid[0] && strcasecmp(vid, "unknown") != 0) p["vehicle_id"] = vid;
      p["status"] = lora_msg["st"] | "unknown";
      // GPS source (uart/fc_mavlink) is not vehicle identity.
      p["source"] = lora_msg["src"] | "navigation_snapshot";
      p["bus"] = lora_msg["bus"] | "";
      if (!lora_msg["rsn"].isNull()) p["reason"] = lora_msg["rsn"];
      if (!lora_msg["sats"].isNull()) p["sats"] = lora_msg["sats"];
      if (!lora_msg["fix"].isNull()) p["gps_fix_type"] = lora_msg["fix"];
      if (!lora_msg["q"].isNull()) p["sequence"] = lora_msg["q"];
      if (!lora_msg["u"].isNull()) p["source_uptime_ms"] = lora_msg["u"];
      if (!lora_msg["a"].isNull()) p["age_ms"] = lora_msg["a"];
      if (!lora_msg["hdop"].isNull()) p["hdop"] = lora_msg["hdop"];
      const bool has_fix =
          lora_msg["fx"].isNull()
              ? typeIs(lora_msg["st"] | "", "fix_3d", "fix_2d")
              : (lora_msg["fx"] | false);
      const bool has_coordinates = !lora_msg["lat"].isNull() && !lora_msg["lon"].isNull();
      const double latitude = lora_msg["lat"] | 0.0;
      const double longitude = lora_msg["lon"] | 0.0;
      const bool coordinates_valid =
          has_fix && has_coordinates && (latitude != 0.0 || longitude != 0.0);
      if (coordinates_valid) {
        p["latitude"] = latitude;
        p["longitude"] = longitude;
        if (!lora_msg["alt"].isNull()) p["altitude_m"] = lora_msg["alt"];
        if (!lora_msg["spd"].isNull()) p["speed_mps"] = lora_msg["spd"];
        if (!lora_msg["hdg"].isNull()) p["heading_deg"] = lora_msg["hdg"];
      }
      // R5.2: forward IMU so ARGO Navigation is partial without GPS.
      if (!lora_msg["imu"].isNull()) {
        p["imu_ok"] = lora_msg["imu"];
        JsonObject imu = p["imu"].to<JsonObject>();
        imu["ok"] = lora_msg["imu"] | false;
        if (!lora_msg["yaw"].isNull()) imu["yaw_deg"] = lora_msg["yaw"];
        if (!lora_msg["roll"].isNull()) imu["roll_deg"] = lora_msg["roll"];
        if (!lora_msg["pitch"].isNull()) imu["pitch_deg"] = lora_msg["pitch"];
      }
      p["has_fix"] = has_fix;
      p["partial"] = true;
    }
    p["packet_kind"] = "full_fallback";
    if (hid[0] && strcasecmp(hid, "unknown") != 0) {
      p["hardware_uid"] = hid;
      out["hid"] = hid;
    }
    if (vid[0] && strcasecmp(vid, "unknown") != 0) {
      p["vehicle_id"] = vid;
      out["vid"] = vid;
    }
    p["rssi"] = rssi;
    p["snr"] = snr;
    return true;
  }

  if (typeIs(type, "fc_snap", "flight_controller_snapshot")) {
    const char* vid = lora_msg["vid"] | "";
    const char* hid = lora_msg["hid"] | "";
    if (vid[0] && strcasecmp(vid, "unknown") != 0) out["src"] = vid;
    else if (hid[0] && strcasecmp(hid, "unknown") != 0) out["src"] = hid;
    else out["src"] = "commander";
    out["t"] = "flight_controller_snapshot";
    out["mid"] = String("tx-fc-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    JsonObject p = out["p"].to<JsonObject>();
    if (lora_msg["p"].is<JsonObjectConst>()) {
      p.set(lora_msg["p"]);
    } else {
      p["schema_version"] = 1;
      if (hid[0] && strcasecmp(hid, "unknown") != 0) p["hardware_uid"] = hid;
      if (vid[0] && strcasecmp(vid, "unknown") != 0) p["vehicle_id"] = vid;
      const bool connected = lora_msg["fc"] | false;
      p["status"] = lora_msg["st"] | (connected ? "connected" : "not_connected");
      p["connected"] = connected;
      p["flight_controller_detected"] = connected;
      if (!lora_msg["rsn"].isNull()) p["reason"] = lora_msg["rsn"];
      if (!lora_msg["sysid"].isNull()) p["mavlink_system_id"] = lora_msg["sysid"];
      if (!lora_msg["compid"].isNull()) p["mavlink_component_id"] = lora_msg["compid"];
      if (!lora_msg["mode"].isNull()) p["mode"] = lora_msg["mode"];
      if (!lora_msg["arm"].isNull()) {
        p["armed"] = lora_msg["arm"];
        p["armed_state_readonly"] = lora_msg["arm"];
      }
      if (!lora_msg["fix"].isNull()) p["gps_fix_type"] = lora_msg["fix"];
      if (!lora_msg["sats"].isNull()) p["gps_sats"] = lora_msg["sats"];
      if (!lora_msg["bat"].isNull()) p["battery_voltage"] = lora_msg["bat"];
      if (!lora_msg["cur"].isNull()) p["battery_current"] = lora_msg["cur"];
      if (!lora_msg["pct"].isNull()) p["battery_percent"] = lora_msg["pct"];
      p["partial"] = true;
      JsonObject safety = p["safety"].to<JsonObject>();
      safety["control_allowed"] = false;
    }
    if (hid[0] && strcasecmp(hid, "unknown") != 0) {
      p["hardware_uid"] = hid;
      out["hid"] = hid;
    }
    if (vid[0] && strcasecmp(vid, "unknown") != 0) {
      p["vehicle_id"] = vid;
      out["vid"] = vid;
    }
    p["rssi"] = rssi;
    p["snr"] = snr;
    return true;
  }

  if (typeIs(type, "vt", "vesc_telemetry")) {
    // Compact LoRa vt → full vesc_telemetry USB JSON for ARGO (telemetry only).
    const char* vid = lora_msg["vid"] | "";
    const char* hid = lora_msg["hid"] | "";
    if (vid[0] && strcasecmp(vid, "unknown") != 0) out["src"] = vid;
    else if (hid[0] && strcasecmp(hid, "unknown") != 0) out["src"] = hid;
    else out["src"] = "commander";
    out["t"] = "vesc_telemetry";
    out["mid"] = String("tx-vt-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    JsonObject p = out["p"].to<JsonObject>();
    if (lora_msg["p"].is<JsonObjectConst>()) {
      p.set(lora_msg["p"]);
    } else {
      p["schema_version"] = 1;
      if (hid[0] && strcasecmp(hid, "unknown") != 0) p["hardware_uid"] = hid;
      if (vid[0] && strcasecmp(vid, "unknown") != 0) p["vehicle_id"] = vid;
      if (!lora_msg["id"].isNull()) p["gateway_id"] = lora_msg["id"];
      if (!lora_msg["seq"].isNull()) p["seq"] = lora_msg["seq"];
      if (!lora_msg["vin"].isNull()) p["vin"] = lora_msg["vin"];
      if (!lora_msg["ib"].isNull()) {
        p["iin"] = lora_msg["ib"];
        p["battery_current"] = lora_msg["ib"];
      }
      if (!lora_msg["im"].isNull()) {
        p["imotor"] = lora_msg["im"];
        p["motor_current"] = lora_msg["im"];
      }
      if (!lora_msg["p"].isNull()) {
        p["pin"] = lora_msg["p"];
        p["input_power"] = lora_msg["p"];
      }
      // Compact du is duty*1000 integer.
      if (!lora_msg["du"].isNull()) {
        const float du = lora_msg["du"].as<float>();
        p["duty"] = du / 1000.0f;
      } else if (!lora_msg["duty"].isNull()) {
        p["duty"] = lora_msg["duty"];
      }
      if (!lora_msg["erpm"].isNull()) p["erpm"] = lora_msg["erpm"];
      if (!lora_msg["tf"].isNull()) p["temp_mos"] = lora_msg["tf"];
      if (!lora_msg["tm"].isNull()) p["temp_motor"] = lora_msg["tm"];
      if (!lora_msg["f"].isNull()) {
        p["fault"] = lora_msg["f"];
        p["fault_code"] = lora_msg["f"];
      }
      if (!lora_msg["ble"].isNull()) p["ble"] = lora_msg["ble"];
      if (!lora_msg["cfg"].isNull()) p["cfg"] = lora_msg["cfg"];
      if (!lora_msg["st"].isNull()) p["status"] = lora_msg["st"];
      p["partial"] = true;
      JsonObject safety = p["safety"].to<JsonObject>();
      safety["control_allowed"] = false;
      safety["motor_control_allowed"] = false;
    }
    if (hid[0] && strcasecmp(hid, "unknown") != 0) {
      p["hardware_uid"] = hid;
      out["hid"] = hid;
    }
    if (vid[0] && strcasecmp(vid, "unknown") != 0) {
      p["vehicle_id"] = vid;
      out["vid"] = vid;
    }
    p["rssi"] = rssi;
    p["snr"] = snr;
    return true;
  }

  if (typeIs(type, "peri_snap", "peripherals_snapshot")) {
    out["src"] = lora_msg["vid"] | lora_msg["src"] | "unknown";
    out["t"] = "peripherals_snapshot";
    out["mid"] = String("tx-peri-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    JsonObject p = out["p"].to<JsonObject>();
    if (lora_msg["p"].is<JsonObjectConst>()) {
      p.set(lora_msg["p"]);
    } else {
      p["schema_version"] = 1;
      p["hardware_uid"] = lora_msg["hid"] | "";
      if (lora_msg["vid"].is<const char*>() && lora_msg["vid"].as<const char*>()[0]) {
        p["vehicle_id"] = lora_msg["vid"];
      }
      p["partial"] = true;
      if (!lora_msg["rsn"].isNull()) p["reason"] = lora_msg["rsn"];
      JsonArray devices = p["peripherals"].to<JsonObject>()["devices"].to<JsonArray>();
      {
        JsonObject d = devices.add<JsonObject>();
        d["device_id"] = "gps0";
        d["device_type"] = "gps";
        d["bus"] = "uart";
        d["status"] = (lora_msg["g"] | false) ? "ok" : "not_connected";
      }
      {
        JsonObject d = devices.add<JsonObject>();
        d["device_id"] = "fc0";
        d["device_type"] = "flight_controller";
        d["bus"] = "mavlink";
        d["status"] = (lora_msg["f"] | false) ? "ok" : "not_connected";
      }
      if (!lora_msg["m"].isNull()) {
        JsonObject d = devices.add<JsonObject>();
        d["device_id"] = "mag0";
        d["device_type"] = "compass";
        d["bus"] = "uart";
        d["status"] = (lora_msg["m"] | false) ? "ok" : "not_connected";
      }
    }
    p["rssi"] = rssi;
    p["snr"] = snr;
    return true;
  }

  if (typeIs(type, "bat_snap", "battery_snapshot")) {
    out["src"] = lora_msg["vid"] | lora_msg["src"] | "unknown";
    out["t"] = "battery_snapshot";
    out["mid"] = String("tx-bat-") + String(millis());
    JsonObject p = out["p"].to<JsonObject>();
    if (lora_msg["p"].is<JsonObjectConst>()) {
      p.set(lora_msg["p"]);
    } else {
      p["hardware_uid"] = lora_msg["hid"] | "";
      if (!lora_msg["bat"].isNull()) p["voltage"] = lora_msg["bat"];
      if (!lora_msg["cur"].isNull()) p["current"] = lora_msg["cur"];
      if (!lora_msg["pct"].isNull()) p["percent"] = lora_msg["pct"];
    }
    p["rssi"] = rssi;
    p["snr"] = snr;
    return true;
  }

  if (typeIs(type, "lq_snap", "link_quality_snapshot")) {
    out["src"] = lora_msg["vid"] | lora_msg["src"] | "unknown";
    out["t"] = "link_quality_snapshot";
    out["mid"] = String("tx-lq-") + String(millis());
    JsonObject p = out["p"].to<JsonObject>();
    if (lora_msg["p"].is<JsonObjectConst>()) {
      p.set(lora_msg["p"]);
    } else {
      p["hardware_uid"] = lora_msg["hid"] | "";
      p["gateway_id"] = config_.tx_id;
    }
    p["rssi"] = lora_msg["rssi"] | rssi;
    p["snr"] = lora_msg["snr"] | snr;
    if (!lora_msg["rtt"].isNull()) p["rtt_ms"] = lora_msg["rtt"];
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

  // M19.0 SAFE loopback replies → NSU USB (echo only).
  // Compact LoRa may use short keys: tr/ap/as/rsn/n — expand for ARGO.
  auto expandLoopbackPayload = [&](JsonObject p, JsonObjectConst lp, bool ok) {
    if (!lp.isNull()) {
      if (!lp["seq"].isNull()) p["seq"] = lp["seq"];
      if (!lp["tr"].isNull()) p["trace_id"] = lp["tr"];
      else if (!lp["trace_id"].isNull()) p["trace_id"] = lp["trace_id"];
      if (!lp["ap"].isNull()) p["axis_primary"] = lp["ap"];
      else if (!lp["axis_primary"].isNull()) p["axis_primary"] = lp["axis_primary"];
      if (!lp["as"].isNull()) p["axis_secondary"] = lp["as"];
      else if (!lp["axis_secondary"].isNull()) p["axis_secondary"] = lp["axis_secondary"];
      if (!lp["n"].isNull() || (!lp["neutral"].isNull() && (lp["neutral"] | false))) {
        p["neutral"] = true;
        p["axis_primary"] = 0.0;
        p["axis_secondary"] = 0.0;
      }
      if (!lp["rsn"].isNull()) {
        const char* rsn = lp["rsn"] | "";
        if (strcmp(rsn, "rl") == 0) p["reason"] = "rate_limited";
        else if (strcmp(rsn, "sz") == 0) p["reason"] = "echo_send_failed";
        else p["reason"] = rsn;
      } else if (!lp["reason"].isNull()) {
        p["reason"] = lp["reason"];
      }
    }
    p["physical_output_enabled"] = false;
    p["loopback"] = true;
    p["commander_received"] = true;
    p["stage"] = ok ? "commander_echo_ack" : "commander_reject";
    p["accepted"] = ok;
    p["rssi"] = rssi;
    p["snr"] = snr;
    const char* hid = lora_msg["hid"] | "";
    if (hid[0]) p["hardware_uid"] = hid;
    const char* vid = lora_msg["vid"] | "";
    if (vid[0]) p["vehicle_id"] = vid;
  };

  if (kM19LoopbackEnabled && typeIs(type, kLoraLoopbackPong, kNsuControlLoopbackPong)) {
    const bool ok = lora_msg["ok"] | true;
    // Expand ultra-compact / binary air frame to USB JSONL.
    out["src"] = lora_msg["vid"] | lora_msg["hid"] | lora_msg["src"] | "unknown";
    if ((out["src"] | "")[0] == 0 || strcmp(out["src"] | "", "unknown") == 0) {
      if (config_.selected_vehicle_id.length() > 0) out["src"] = config_.selected_vehicle_id;
    }
    out["t"] = kNsuControlLoopbackPong;
    out["mid"] = String("tx-lbpong-") + String(millis());
    // Resolve binary ack_tag → original NSU mid when present; fallback by seq.
    const uint16_t ack_tag = lora_msg["p"]["ack_tag"] | 0;
    const uint16_t seq = static_cast<uint16_t>(lora_msg["p"]["seq"] | 0);
    const bool is_bin = lora_msg["bin"] | false;
    if (is_bin && config_.resolve_ping_ack) {
      const char* resolved = nullptr;
      if (ack_tag != 0) resolved = config_.resolve_ping_ack(ack_tag);
      if ((!resolved || !resolved[0]) && seq != 0 && config_.resolve_ping_ack_seq) {
        resolved = config_.resolve_ping_ack_seq(seq);
      }
      if (resolved && resolved[0]) out["ack"] = resolved;
      else if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    } else if (lora_msg["ack"].is<const char*>()) {
      out["ack"] = lora_msg["ack"];
    }
    out["ok"] = ok;
    JsonObject p = out["p"].to<JsonObject>();
    expandLoopbackPayload(p, lora_msg["p"].as<JsonObjectConst>(), ok);
    p["physical_output_enabled"] = false;
    p["pong_payload"] = is_bin ? "binary_12b" : "ultra_compact";
    if (is_bin) p["payload_bytes"] = lora_msg["payload_bytes"] | 12;
    if (config_.selected_vehicle_id.length() > 0 && p["vehicle_id"].isNull()) {
      p["vehicle_id"] = config_.selected_vehicle_id;
    }
    return true;
  }
  if (kM19LoopbackEnabled &&
      typeIs(type, kLoraLoopbackIntentAck, kNsuControlLoopbackIntentEcho)) {
    const bool ok = lora_msg["ok"] | true;
    out["src"] = lora_msg["vid"] | lora_msg["hid"] | lora_msg["src"] | "unknown";
    out["t"] = kNsuControlLoopbackIntentEcho;
    out["mid"] = String("tx-lbiecho-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    out["ok"] = ok;
    JsonObject p = out["p"].to<JsonObject>();
    expandLoopbackPayload(p, lora_msg["p"].as<JsonObjectConst>(), ok);
    if (ok) p["echoed"] = true;
    return true;
  }
  if (kM19LoopbackEnabled && typeIs(type, kLoraLoopbackNeutralAck, kNsuControlNeutralEcho)) {
    const bool ok = lora_msg["ok"] | true;
    out["src"] = lora_msg["vid"] | lora_msg["hid"] | lora_msg["src"] | "unknown";
    out["t"] = kNsuControlNeutralEcho;
    out["mid"] = String("tx-lbnecho-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    out["ok"] = ok;
    JsonObject p = out["p"].to<JsonObject>();
    expandLoopbackPayload(p, lora_msg["p"].as<JsonObjectConst>(), ok);
    p["neutral"] = true;
    return true;
  }
  if (kM19LoopbackEnabled && typeIs(type, kNsuBenchOutputAck, nullptr)) {
    const bool ok = lora_msg["ok"] | true;
    out["src"] = lora_msg["vid"] | lora_msg["hid"] | lora_msg["src"] | "unknown";
    out["t"] = kNsuBenchOutputAck;
    out["mid"] = String("tx-boa-") + String(millis());
    if (lora_msg["ack"].is<const char*>()) out["ack"] = lora_msg["ack"];
    out["ok"] = ok;
    JsonObject p = out["p"].to<JsonObject>();
    JsonObjectConst lp = lora_msg["p"].as<JsonObjectConst>();
    if (!lp.isNull()) {
      if (!lp["seq"].isNull()) p["seq"] = lp["seq"];
      if (!lp["steering_percent"].isNull()) p["steering_percent"] = lp["steering_percent"];
      if (!lp["throttle_percent"].isNull()) p["throttle_percent"] = lp["throttle_percent"];
      else p["throttle_percent"] = 0;
      if (!lp["accepted"].isNull()) p["accepted"] = lp["accepted"];
      if (!lp["applied"].isNull()) p["applied"] = lp["applied"];
      if (!lp["limited"].isNull()) p["limited"] = lp["limited"];
      if (!lp["physical_output"].isNull()) p["physical_output"] = lp["physical_output"];
      if (!lp["enabled"].isNull()) p["enabled"] = lp["enabled"];
    }
    p["physical_output_enabled"] = false;
    p["kind"] = kNsuBenchOutputAck;
    return true;
  }

  return false;
}
