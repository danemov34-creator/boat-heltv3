#include "sensor_protocol.h"

#include "sensor_config.h"

void SensorProtocol::resetMid() { mid_seq_ = 0; }

void SensorProtocol::fillEnvelope(JsonDocument& doc) const {
  doc.clear();
  doc["v"] = 1;
  doc["src"] = kPico2Src;
  doc["dst"] = kPico2DstCmd;
  doc["t"] = "pico_sensor_status";
  char mid_buf[20];
  snprintf(mid_buf, sizeof(mid_buf), "pico-sensors-%03lu", static_cast<unsigned long>(++mid_seq_));
  doc["mid"] = mid_buf;
}

void SensorProtocol::fillMagnetometer(JsonObject mag_obj, const MagnetometerStatus& mag) const {
  mag_obj["present"] = mag.present;
  mag_obj["source"] = "pico2_i2c";
  mag_obj["model"] = "LIS3MDL";
  mag_obj["module"] = "Troyka-10-DOF-v2";
  mag_obj["ok"] = mag.ok;
  mag_obj["status"] = mag.status;
  mag_obj["used_for_heading"] = false;
  mag_obj["used_for_control"] = false;
  if (mag.bus[0]) mag_obj["bus"] = mag.bus;
  if (mag.present) {
    if (mag.address_str[0]) mag_obj["address"] = mag.address_str;
    mag_obj["bus"] = mag.bus;
    mag_obj["calibrated"] = mag.calibrated;
    mag_obj["calibration_state"] = mag.calibration_state;
    mag_obj["samples"] = mag.samples;
    mag_obj["read_errors"] = mag.read_errors;
    mag_obj["saturated"] = mag.saturated;
    mag_obj["age_ms"] = mag.age_ms;
    if (mag.has_reading) {
      mag_obj["x_uT"] = mag.x_uT;
      mag_obj["y_uT"] = mag.y_uT;
      mag_obj["z_uT"] = mag.z_uT;
      mag_obj["magnitude_uT"] = mag.magnitude_uT;
      mag_obj["temperature_c"] = mag.temperature_c;
    }
  }
}

bool SensorProtocol::emitSensorStatus(JsonDocument& doc, const MagnetometerStatus& mag,
                                      const unsigned long uptime_ms) const {
  fillEnvelope(doc);
  JsonObject p = doc["p"].to<JsonObject>();
  p["node_id"] = PICO2_NODE_ID;
  p["uptime_ms"] = uptime_ms;
  JsonObject sensors = p["sensors"].to<JsonObject>();
  JsonObject mag_obj = sensors["magnetometer"].to<JsonObject>();
  fillMagnetometer(mag_obj, mag);
  return true;
}

bool SensorProtocol::emitMagRaw(JsonDocument& doc, const MagnetometerStatus& mag) const {
  fillEnvelope(doc);
  doc["t"] = "pico_mag_raw";
  JsonObject p = doc["p"].to<JsonObject>();
  p["node_id"] = PICO2_NODE_ID;
  p["x_uT"] = mag.x_uT;
  p["y_uT"] = mag.y_uT;
  p["z_uT"] = mag.z_uT;
  p["magnitude_uT"] = mag.magnitude_uT;
  p["temperature_c"] = mag.temperature_c;
  return true;
}

bool SensorProtocol::emitHelp(JsonDocument& doc) const {
  fillEnvelope(doc);
  doc["t"] = "pico_help";
  JsonObject p = doc["p"].to<JsonObject>();
  JsonArray cmds = p["commands"].to<JsonArray>();
  cmds.add("mag_init");
  cmds.add("mag_status");
  cmds.add("i2c_scan");
  cmds.add("i2c_debug");
  cmds.add("mag_raw_on");
  cmds.add("mag_raw_off");
  cmds.add("sensor_status_once");
  cmds.add("help");
  return true;
}
