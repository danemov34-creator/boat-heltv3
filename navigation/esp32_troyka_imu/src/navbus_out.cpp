#include "navbus_out_link.h"

#include "navbus_out.h"
#include "sensor_config.h"

#include <math.h>
#include <stdio.h>

namespace {

float sanitizeF(float v) {
  if (!isfinite(v)) return 0.0f;
  return v;
}

}  // namespace

void NavBusOut::begin() {
  boot_ms_ = millis();
#if !ESP32_NAVBUS_ENABLED
  ready_ = false;
  return;
#else
  serial_ = new HardwareSerial(ESP32_NAVBUS_UART_NUM);
  // TX-only to Commander is enough; RX pin reserved for optional future ACK.
  serial_->begin(ESP32_NAVBUS_BAUD, SERIAL_8N1, ESP32_NAVBUS_RX_PIN, ESP32_NAVBUS_TX_PIN);
  ready_ = true;
#endif
}

void NavBusOut::emitLine(JsonDocument& doc) {
  if (!ready_ || !serial_) return;
  char mid[24];
  snprintf(mid, sizeof(mid), "nav-%03lu", static_cast<unsigned long>(++mid_seq_ % 1000));
  doc["v"] = 1;
  doc["src"] = "nav";
  doc["dst"] = "cmd";
  doc["mid"] = mid;
  doc["seq"] = mid_seq_;
  doc["ts"] = millis() - boot_ms_;
  serializeJson(doc, *serial_);
  serial_->println();
}

void NavBusOut::emitHb(const unsigned long now_ms) {
  JsonDocument doc;
  doc["t"] = "nav_hb";
  JsonObject p = doc["p"].to<JsonObject>();
  p["nav_id"] = ESP32_NAV_ID;
  p["vehicle_id"] = ESP32_VEHICLE_ID;
  p["ok"] = true;
  p["uptime_ms"] = now_ms - boot_ms_;
  emitLine(doc);
}

void NavBusOut::emitGps(const GpsStatus& gps) {
  JsonDocument doc;
  doc["t"] = "nav_gps";
  JsonObject p = doc["p"].to<JsonObject>();
  const bool valid_fix =
      gps.has_fix && gps.valid_location && (gps.lat != 0.0 || gps.lon != 0.0);
  p["fix"] = gps.fix_type;
  p["sats"] = gps.sats;
  p["has_fix"] = valid_fix;
  p["valid_location"] = valid_fix;
  if (valid_fix) {
    p["lat"] = gps.lat;
    p["lon"] = gps.lon;
  }
  p["alt_m"] = sanitizeF(gps.altitude_m);
  p["hdop"] = sanitizeF(gps.hdop);
  p["speed_kmph"] = sanitizeF(gps.speed_kmph);
  p["course_deg"] = sanitizeF(gps.course_deg);
  p["age_ms"] = gps.age_ms;
  p["uptime_ms"] = millis() - boot_ms_;
  p["ok"] = gps.gps_ok || gps.has_fix || gps.rx_bytes > 0;
  emitLine(doc);
}

void NavBusOut::emitImu(const ImuStatus& imu) {
  // Compact fixed-format JSON avoids NaN and long float spam that breaks Commander parse.
  if (!ready_ || !serial_) return;
  char mid[24];
  snprintf(mid, sizeof(mid), "nav-%03lu", static_cast<unsigned long>(++mid_seq_ % 1000));
  char line[320];
  const int n = snprintf(
      line, sizeof(line),
      "{\"v\":1,\"src\":\"nav\",\"dst\":\"cmd\",\"t\":\"nav_imu\",\"mid\":\"%s\","
      "\"seq\":%lu,\"ts\":%lu,"
      "\"p\":{\"roll_deg\":%.2f,\"pitch_deg\":%.2f,\"yaw_deg\":%.2f,"
      "\"ax\":%.3f,\"ay\":%.3f,\"az\":%.3f,\"gx\":%.3f,\"gy\":%.3f,\"gz\":%.3f,\"ok\":%s}}",
      mid, static_cast<unsigned long>(mid_seq_),
      static_cast<unsigned long>(millis() - boot_ms_), sanitizeF(imu.roll_deg),
      sanitizeF(imu.pitch_deg), sanitizeF(imu.yaw_deg), sanitizeF(imu.ax), sanitizeF(imu.ay),
      sanitizeF(imu.az), sanitizeF(imu.gx), sanitizeF(imu.gy), sanitizeF(imu.gz),
      imu.ok ? "true" : "false");
  if (n > 0 && n < static_cast<int>(sizeof(line))) {
    serial_->println(line);
  }
}

void NavBusOut::emitStatus(const GpsStatus& gps, const ImuStatus& imu) {
  JsonDocument doc;
  doc["t"] = "nav_status";
  JsonObject p = doc["p"].to<JsonObject>();
  p["gps_ok"] = gps.gps_ok || gps.has_fix || gps.rx_bytes > 0;
  p["imu_ok"] = imu.ok || imu.mag_ok;
  p["ultrasonic_ok"] = false;
  p["sensors_ok"] =
      (gps.gps_ok || gps.has_fix || gps.rx_bytes > 0) && (imu.ok || imu.mag_ok);
  emitLine(doc);
}

void NavBusOut::update(const unsigned long now_ms, const GpsNeo& gps, const ImuStatus& imu) {
  if (!ready_) return;
  if (now_ms - last_hb_ms_ >= ESP32_NAVBUS_HB_INTERVAL_MS) {
    last_hb_ms_ = now_ms;
    emitHb(now_ms);
  }
  if (now_ms - last_gps_ms_ >= ESP32_NAVBUS_GPS_INTERVAL_MS) {
    last_gps_ms_ = now_ms;
    emitGps(gps.status());
  }
  if (now_ms - last_imu_ms_ >= ESP32_NAVBUS_IMU_INTERVAL_MS) {
    last_imu_ms_ = now_ms;
    emitImu(imu);
  }
  if (now_ms - last_status_ms_ >= ESP32_NAVBUS_STATUS_INTERVAL_MS) {
    last_status_ms_ = now_ms;
    emitStatus(gps.status(), imu);
  }
}
