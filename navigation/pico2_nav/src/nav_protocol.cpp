#include "nav_protocol.h"

#include "nav_config.h"

void NavProtocol::resetMid() { mid_seq_ = 0; }

const char* NavProtocol::nextMid(char* buf, size_t len) const {
  ++mid_seq_;
  snprintf(buf, len, "nav-%06lu", static_cast<unsigned long>(mid_seq_));
  return buf;
}

void NavProtocol::fillEnvelope(JsonDocument& doc, const char* type) const {
  doc.clear();
  doc["v"] = NAV_PROTOCOL_VERSION;
  doc["src"] = kNavSrc;
  doc["dst"] = kNavDst;
  doc["t"] = type;
  char mid_buf[16];
  doc["mid"] = nextMid(mid_buf, sizeof(mid_buf));
  doc["ts"] = millis();
}

bool NavProtocol::emitBoot(JsonDocument& doc) const {
  fillEnvelope(doc, "nav_boot");
  JsonObject p = doc["p"].to<JsonObject>();
  p["nav_id"] = NAV_ID;
  p["vehicle_id"] = NAV_VEHICLE_ID;
  p["board"] = kNavBoardName;
  p["fw"] = NAV_FW_VERSION;
  p["fake_sensors"] = NAV_FAKE_SENSORS;
  p["gps_enabled"] = NAV_GPS_ENABLED;
  return true;
}

bool NavProtocol::emitHeartbeat(JsonDocument& doc, const NavStats& stats) const {
  fillEnvelope(doc, "nav_hb");
  JsonObject p = doc["p"].to<JsonObject>();
  p["nav_id"] = NAV_ID;
  p["vehicle_id"] = NAV_VEHICLE_ID;
  p["ok"] = !stats.internal_error;
  p["uptime_ms"] = millis() - stats.boot_ms;
  return true;
}

bool NavProtocol::emitStatus(JsonDocument& doc, const NavStats& stats, const NavStatusFlags& flags) const {
  fillEnvelope(doc, "nav_status");
  JsonObject p = doc["p"].to<JsonObject>();
  p["nav_id"] = NAV_ID;
  p["sensors_ok"] = flags.sensors_ok;
  p["gps_ok"] = flags.gps_ok;
  p["gps_has_fix"] = flags.gps_has_fix;
  p["gps_sats"] = flags.gps_sats;
  p["gps_rx_bytes"] = flags.gps_rx_bytes;
  p["lidar_ok"] = flags.lidar_ok;
  p["ultrasonic_ok"] = flags.ultrasonic_ok;
  p["baro_ok"] = flags.baro_ok;
  p["fake_sensors"] = flags.fake_sensors;
  p["uptime_ms"] = millis() - stats.boot_ms;
  p["tx_count"] = stats.tx_count;
  p["rx_lines"] = stats.rx_lines;
  p["command_count"] = stats.command_count;
  if (stats.last_command[0]) p["last_command"] = stats.last_command;
  if (stats.last_error[0]) p["last_error"] = stats.last_error;
  return true;
}

bool NavProtocol::emitGpsStatus(JsonDocument& doc, const GpsStatus& gps) const {
  fillEnvelope(doc, "gps_status");
  JsonObject p = doc["p"].to<JsonObject>();
  p["enabled"] = gps.enabled;
  p["gps_ok"] = gps.gps_ok;
  p["has_fix"] = gps.has_fix;
  p["valid_location"] = gps.valid_location;
  p["fix"] = gps.fix_type;
  p["sats"] = gps.sats;
  p["hdop"] = gps.hdop;
  if (gps.valid_location) {
    p["lat"] = gps.lat;
    p["lon"] = gps.lon;
  }
  if (gps.altitude_m != 0.0f || gps.has_fix) p["alt_m"] = gps.altitude_m;
  p["speed_kmph"] = gps.speed_kmph;
  p["course_deg"] = gps.course_deg;
  p["age_ms"] = gps.age_ms;
  p["rx_bytes"] = gps.rx_bytes;
  p["sentences"] = gps.sentence_count;
  p["checksum_fail"] = gps.failed_checksum_count;
  if (gps.last_error[0]) p["last_error"] = gps.last_error;
  return true;
}

bool NavProtocol::emitGpsRaw(JsonDocument& doc, const char* line) const {
  fillEnvelope(doc, "gps_raw");
  JsonObject p = doc["p"].to<JsonObject>();
  p["line"] = line;
  return true;
}

bool NavProtocol::emitSensor(JsonDocument& doc, const NavSensorSnapshot& snap) const {
  fillEnvelope(doc, "nav_sensor");
  JsonObject p = doc["p"].to<JsonObject>();
  p["gps_fix"] = snap.gps_fix;
  p["sats"] = snap.sats;
  p["lat"] = snap.lat;
  p["lon"] = snap.lon;
  p["front_m"] = snap.front_m;
  p["left_m"] = snap.left_m;
  p["right_m"] = snap.right_m;
  p["baro_hpa"] = snap.baro_hpa;
  p["temp_c"] = snap.temp_c;
  p["uptime_ms"] = millis();
  return true;
}

bool NavProtocol::emitObstacleSummary(JsonDocument& doc, const NavObstacleSummary& obs) const {
  fillEnvelope(doc, "obstacle_summary");
  JsonObject p = doc["p"].to<JsonObject>();
  p["nearest_m"] = obs.nearest_m;
  p["bearing_deg"] = obs.bearing_deg;
  p["front_blocked"] = obs.front_blocked;
  p["left_blocked"] = obs.left_blocked;
  p["right_blocked"] = obs.right_blocked;
  p["confidence"] = obs.confidence;
  p["uptime_ms"] = millis();
  return true;
}

bool NavProtocol::emitPong(JsonDocument& doc, const char* ack_mid) const {
  fillEnvelope(doc, "nav_pong");
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  JsonObject p = doc["p"].to<JsonObject>();
  p["ok"] = true;
  p["uptime_ms"] = millis();
  return true;
}

bool NavProtocol::emitHelp(JsonDocument& doc) const {
  fillEnvelope(doc, "nav_help");
  JsonObject p = doc["p"].to<JsonObject>();
  JsonArray cmds = p["commands"].to<JsonArray>();
  cmds.add("help");
  cmds.add("status");
  cmds.add("ping");
  cmds.add("gps");
  cmds.add("gps_raw_on");
  cmds.add("gps_raw_off");
  cmds.add("reset_stats");
  return true;
}

bool NavProtocol::emitError(JsonDocument& doc, const char* reason) const {
  fillEnvelope(doc, "nav_error");
  doc["ok"] = false;
  if (reason) doc["reason"] = reason;
  JsonObject p = doc["p"].to<JsonObject>();
  p["uptime_ms"] = millis();
  return true;
}
