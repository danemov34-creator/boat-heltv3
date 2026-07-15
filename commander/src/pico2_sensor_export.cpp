#include "pico2_sensor_types.h"

#include <string.h>

const char* magnetometerSensorSummary(const Pico2SensorNodeStatus& node) {
  if (!node.seen) return "not_seen";
  if (!node.magnetometer.present) return "not_detected";
  if (strcmp(node.magnetometer.status, "ok") == 0) {
    return node.magnetometer.calibrated ? "present_calibrated" : "present_uncalibrated";
  }
  if (strcmp(node.magnetometer.status, "not_detected") == 0) return "not_detected";
  if (strcmp(node.magnetometer.status, "stale") == 0) return "present_stale";
  if (strcmp(node.magnetometer.status, "read_error") == 0) return "present_error";
  if (strcmp(node.magnetometer.status, "saturated") == 0) return "present_saturated";
  return "present_uncalibrated";
}

void fillMagNotSeenJson(const JsonObject mag) {
  mag["present"] = false;
  mag["source"] = "pico2_i2c";
  mag["model"] = "MLX90393";
  mag["module"] = "CJMCU-90393";
  mag["ok"] = false;
  mag["status"] = "pico2_not_seen";
  mag["used_for_heading"] = false;
  mag["used_for_control"] = false;
}

void fillMagNotSeenVehicleJson(const JsonObject mag) {
  fillMagNotSeenJson(mag);
}

void fillMagnetometerPassportJson(const JsonObject mag, const Pico2SensorNodeStatus& node) {
  const CmdMagnetometerStatus& m = node.magnetometer;
  mag["present"] = m.present;
  mag["source"] = "pico2_i2c";
  mag["model"] = "MLX90393";
  mag["module"] = "CJMCU-90393";
  mag["ok"] = m.ok;
  mag["status"] = m.status;
  mag["calibrated"] = m.calibrated;
  mag["calibration_state"] = m.calibration_state;
  mag["used_for_heading"] = false;
  mag["used_for_control"] = false;
  mag["saturated"] = m.saturated;
  mag["samples"] = m.samples;
  mag["read_errors"] = m.read_errors;
  mag["age_ms"] = m.age_ms;
  if (m.address[0]) mag["address"] = m.address;
  if (m.has_reading) {
    mag["x_uT"] = m.x_uT;
    mag["y_uT"] = m.y_uT;
    mag["z_uT"] = m.z_uT;
    mag["magnitude_uT"] = m.magnitude_uT;
    mag["temperature_c"] = m.temperature_c;
  } else {
    mag["x_uT"].set(nullptr);
    mag["y_uT"].set(nullptr);
    mag["z_uT"].set(nullptr);
    mag["magnitude_uT"].set(nullptr);
    mag["temperature_c"].set(nullptr);
  }
  JsonObject sensor_node = mag["sensor_node"].to<JsonObject>();
  sensor_node["type"] = "pico2";
  sensor_node["node_id"] = node.node_id[0] ? node.node_id : "unknown";
  sensor_node["link"] = "local_uart";
}

void fillMagnetometerVehicleJson(const JsonObject mag, const Pico2SensorNodeStatus& node) {
  const CmdMagnetometerStatus& m = node.magnetometer;
  mag["present"] = m.present;
  mag["source"] = "pico2_i2c";
  mag["model"] = "MLX90393";
  mag["module"] = "CJMCU-90393";
  mag["ok"] = m.ok;
  mag["status"] = m.status;
  mag["calibrated"] = m.calibrated;
  mag["used_for_heading"] = false;
  mag["used_for_control"] = false;
  mag["samples"] = m.samples;
  mag["read_errors"] = m.read_errors;
  mag["age_ms"] = m.age_ms;
  if (m.has_reading) {
    mag["x_uT"] = m.x_uT;
    mag["y_uT"] = m.y_uT;
    mag["z_uT"] = m.z_uT;
    mag["magnitude_uT"] = m.magnitude_uT;
    mag["temperature_c"] = m.temperature_c;
  } else {
    mag["x_uT"].set(nullptr);
    mag["y_uT"].set(nullptr);
    mag["z_uT"].set(nullptr);
    mag["magnitude_uT"].set(nullptr);
    mag["temperature_c"].set(nullptr);
  }
}

void fillMagCompactJson(const JsonObject mg, const Pico2SensorNodeStatus& node) {
  const CmdMagnetometerStatus& m = node.magnetometer;
  mg["seen"] = node.seen;
  if (node.node_id[0]) mg["nid"] = node.node_id;
  mg["ok"] = m.ok;
  mg["st"] = m.status;
  mg["cal"] = m.calibrated;
  mg["age"] = m.age_ms;
  mg["sn"] = m.samples;
  mg["err"] = m.read_errors;
  if (m.has_reading) {
    mg["x"] = m.x_uT;
    mg["y"] = m.y_uT;
    mg["z"] = m.z_uT;
    mg["mag"] = m.magnitude_uT;
    mg["tmp"] = m.temperature_c;
  }
}
