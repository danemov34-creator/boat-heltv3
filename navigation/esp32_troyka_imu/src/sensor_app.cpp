#include "sensor_app.h"

#include "sensor_config.h"

#include <ArduinoJson.h>

#include "imu_types.h"
#include "navbus_out.h"

namespace {

bool strEqI(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    char ca = *a++;
    char cb = *b++;
    if (ca >= 'A' && ca <= 'Z') ca += 32;
    if (cb >= 'A' && cb <= 'Z') cb += 32;
    if (ca != cb) return false;
  }
  return *a == 0 && *b == 0;
}

void appendImuFields(JsonObject p, const ImuStatus& imu) {
  p["present"] = imu.present;
  p["ok"] = imu.ok;
  p["status"] = imu.status;
  p["accel_ok"] = imu.accel_ok;
  p["gyro_ok"] = imu.gyro_ok;
  p["mag_ok"] = imu.mag_ok;
  if (imu.accel_addr) p["accel_address"] = imu.accel_addr_str;
  if (imu.gyro_addr) p["gyro_address"] = imu.gyro_addr_str;
  p["model"] = "Troyka-10-DOF-v2";
  p["accel"] = "LIS331DLH";
  p["gyro"] = "I3G4250D";
  p["mag"] = "LIS3MDL";
  p["ax"] = imu.ax;
  p["ay"] = imu.ay;
  p["az"] = imu.az;
  p["gx"] = imu.gx;
  p["gy"] = imu.gy;
  p["gz"] = imu.gz;
  p["roll_deg"] = imu.roll_deg;
  p["pitch_deg"] = imu.pitch_deg;
  p["yaw_deg"] = imu.yaw_deg;
  p["samples"] = imu.samples;
  p["read_errors"] = imu.read_errors;
  p["age_ms"] = imu.age_ms;
}

void appendMagFields(JsonObject p, const MagnetometerStatus& mag) {
  p["present"] = mag.present;
  p["ok"] = mag.ok;
  p["status"] = mag.status;
  p["model"] = "LIS3MDL";
  p["module"] = "Troyka-10-DOF-v2";
  p["bus"] = mag.bus;
  if (mag.address != 0) p["address"] = mag.address_str;
  p["calibrated"] = mag.calibrated;
  p["calibration_state"] = mag.calibration_state;
  p["x_uT"] = mag.x_uT;
  p["y_uT"] = mag.y_uT;
  p["z_uT"] = mag.z_uT;
  p["magnitude_uT"] = mag.magnitude_uT;
  p["temperature_c"] = mag.temperature_c;
  p["age_ms"] = mag.age_ms;
  p["samples"] = mag.samples;
  p["read_errors"] = mag.read_errors;
  p["saturated"] = mag.saturated;
}

void appendGpsFields(JsonObject p, const GpsStatus& gps) {
  p["enabled"] = gps.enabled;
  p["gps_ok"] = gps.gps_ok;
  p["has_fix"] = gps.has_fix;
  p["valid_location"] = gps.valid_location;
  p["fix"] = gps.fix_type;
  p["sats"] = gps.sats;
  p["hdop"] = gps.hdop;
  p["lat"] = gps.valid_location ? gps.lat : 0.0;
  p["lon"] = gps.valid_location ? gps.lon : 0.0;
  p["alt_m"] = gps.altitude_m;
  p["speed_kmph"] = gps.speed_kmph;
  p["course_deg"] = gps.course_deg;
  p["age_ms"] = gps.age_ms;
  p["rx_bytes"] = gps.rx_bytes;
  p["sentences"] = gps.sentence_count;
  p["checksum_fail"] = gps.failed_checksum_count;
  p["rx_pin"] = gps.rx_pin;
  p["tx_pin"] = gps.tx_pin;
  if (gps.last_error[0] != '\0') p["last_error"] = gps.last_error;
}

void appendDepthFields(JsonObject p, const DepthStatus& depth) {
  p["present"] = depth.present;
  p["ok"] = depth.ok;
  p["status"] = depth.status;
  p["model"] = "AJ-SR04M";
  p["raw_cm"] = depth.raw_cm;
  p["filtered_cm"] = depth.filtered_cm;
  p["depth_m"] = depth.depth_m;
  p["trig_pin"] = depth.trig_pin;
  p["echo_pin"] = depth.echo_pin;
  p["age_ms"] = depth.age_ms;
  p["samples"] = depth.samples;
  p["read_errors"] = depth.read_errors;
  p["rejected"] = depth.rejected;
  p["echo_idle"] = depth.echo_idle;
  p["gpio18_idle"] = depth.gpio18_idle;
  p["gpio19_idle"] = depth.gpio19_idle;
  p["filter"] = "median5+ema";
  p["bus"] = "trig_echo";
  p["protocol"] = "hc_sr04_mode1";
}

void sendJsonDoc(JsonDocument& doc, SensorStats& stats) {
  char mid[16];
  snprintf(mid, sizeof(mid), "esp32-%06lu", static_cast<unsigned long>(++stats.tx_count));
  doc["v"] = 1;
  doc["src"] = kEsp32Src;
  doc["dst"] = "debug";
  doc["mid"] = mid;
  doc["ts"] = millis() - stats.boot_ms;
  serializeJson(doc, Serial);
  Serial.println();
}

}  // namespace

void SensorApp::setup() {
  pinMode(ESP32_LED_IMU_PIN, OUTPUT);
  pinMode(ESP32_LED_GPS_PIN, OUTPUT);
  digitalWrite(ESP32_LED_IMU_PIN, LOW);
  digitalWrite(ESP32_LED_GPS_PIN, LOW);

  for (int i = 0; i < 3; i++) {
    digitalWrite(ESP32_LED_IMU_PIN, HIGH);
    delay(100);
    digitalWrite(ESP32_LED_IMU_PIN, LOW);
    digitalWrite(ESP32_LED_GPS_PIN, HIGH);
    delay(100);
    digitalWrite(ESP32_LED_GPS_PIN, LOW);
  }

  const unsigned long boot_ms = millis();
  last_imu_led_ms_ = boot_ms;
  last_gps_led_ms_ = boot_ms;
  last_status_ms_ = boot_ms;
  last_gps_status_ms_ = boot_ms;
  last_depth_status_ms_ = boot_ms;
  last_mag_raw_ms_ = boot_ms;
  stats_.boot_ms = boot_ms;

  Serial.begin(115200);
  delay(kSerialWaitMs);
#if ESP32_GPS_ENABLED
  gps_.begin();
#endif
#if ESP32_DEPTH_ENABLED
  depth_.begin();
#endif
  navbus_.begin();
  emitBoot();
}

void SensorApp::requestMagInit() {
  if (mag_inited_) return;
  if (!mag_scan_active_) {
    mag_scan_active_ = true;
    magnetometer_.startDetect();
  }
}

void SensorApp::restartMagDetect(const unsigned long budget_ms) {
  mag_inited_ = false;
  mag_scan_active_ = false;
  magnetometer_.begin();
  mag_inited_ = true;
  mag_scan_active_ = false;
  (void)budget_ms;
}

void SensorApp::advanceMagScan(const unsigned long budget_ms) {
  if (!mag_scan_active_ || magnetometer_.isDetectComplete()) {
    if (mag_scan_active_ && magnetometer_.isDetectComplete()) {
      mag_scan_active_ = false;
      mag_inited_ = true;
    }
    return;
  }
  const unsigned long deadline = millis() + budget_ms;
  while (mag_scan_active_ && !magnetometer_.isDetectComplete() && millis() < deadline) {
    if (magnetometer_.stepDetect()) {
      mag_scan_active_ = false;
      mag_inited_ = true;
      break;
    }
  }
}

void SensorApp::refreshMagAge(const unsigned long now_ms) { magnetometer_.refreshAge(now_ms); }

void SensorApp::updateMag(const unsigned long now_ms) {
  if (!mag_inited_ || !magnetometer_.isAvailable()) return;
  magnetometer_.read(now_ms);
  refreshMagAge(now_ms);
}

void SensorApp::updateImu(const unsigned long now_ms) {
  if (!imu_inited_) {
    if (!mag_inited_) return;
    imu_inited_ = true;
    imu_.begin();
  }
  imu_.read(now_ms, magnetometer_.status());
}

void SensorApp::updateDepth(const unsigned long now_ms) {
#if ESP32_DEPTH_ENABLED
  depth_.read(now_ms);
#endif
}

void SensorApp::emitSensorStatusOnce() {
  JsonDocument doc;
  doc["t"] = "esp32_sensor_status";
  JsonObject p = doc["p"].to<JsonObject>();
  p["node_id"] = ESP32_NODE_ID;
  p["fw"] = ESP32_FW_VERSION;
  p["uptime_ms"] = millis() - stats_.boot_ms;
  p["sda_pin"] = ESP32_I2C_SDA_PIN;
  p["scl_pin"] = ESP32_I2C_SCL_PIN;
  p["led_imu_pin"] = ESP32_LED_IMU_PIN;
  p["led_gps_pin"] = ESP32_LED_GPS_PIN;
  appendMagFields(p["magnetometer"].to<JsonObject>(), magnetometer_.status());
  appendImuFields(p["imu"].to<JsonObject>(), imu_.status());
#if ESP32_DEPTH_ENABLED
  appendDepthFields(p["depth"].to<JsonObject>(), depth_.status());
#endif
  sendJsonDoc(doc, stats_);
}

void SensorApp::emitDepthStatusOnce() {
  JsonDocument doc;
  doc["t"] = "depth_status";
  appendDepthFields(doc["p"].to<JsonObject>(), depth_.status());
  sendJsonDoc(doc, stats_);
}

void SensorApp::emitGpsStatusOnce() {
  JsonDocument doc;
  doc["t"] = "gps_status";
  appendGpsFields(doc["p"].to<JsonObject>(), gps_.status());
  sendJsonDoc(doc, stats_);
}

void SensorApp::emitGpsRaw(const char* line) {
  JsonDocument doc;
  doc["t"] = "gps_raw";
  doc["p"]["line"] = line;
  sendJsonDoc(doc, stats_);
}

void SensorApp::maybeEmitPeriodic(const unsigned long now_ms) {
  if (now_ms - last_status_ms_ >= ESP32_SENSOR_STATUS_INTERVAL_MS) {
    last_status_ms_ = now_ms;
    emitSensorStatusOnce();
  }
#if ESP32_GPS_ENABLED
  if (now_ms - last_gps_status_ms_ >= ESP32_GPS_STATUS_INTERVAL_MS) {
    last_gps_status_ms_ = now_ms;
    emitGpsStatusOnce();
  }
#endif
#if ESP32_DEPTH_ENABLED
  if (now_ms - last_depth_status_ms_ >= ESP32_DEPTH_STATUS_INTERVAL_MS) {
    last_depth_status_ms_ = now_ms;
    emitDepthStatusOnce();
  }
#endif
  if (mag_raw_enabled_ && now_ms - last_mag_raw_ms_ >= ESP32_MAG_RAW_INTERVAL_MS) {
    last_mag_raw_ms_ = now_ms;
    const MagnetometerStatus& mag = magnetometer_.status();
    JsonDocument doc;
    doc["t"] = "esp32_mag_raw";
    JsonObject p = doc["p"].to<JsonObject>();
    p["x_uT"] = mag.x_uT;
    p["y_uT"] = mag.y_uT;
    p["z_uT"] = mag.z_uT;
    p["magnitude_uT"] = mag.magnitude_uT;
    sendJsonDoc(doc, stats_);
  }
}

void SensorApp::updateImuLed(const unsigned long now_ms) {
  const ImuStatus& imu = imu_.status();
  const MagnetometerStatus& mag = magnetometer_.status();
  unsigned long half = kLedImuFailHalfMs;

  if (imu.ok && imu.accel_ok && imu.gyro_ok) {
    half = kLedImuOkHalfMs;
  } else if (mag.present && (mag.saturated || strcmp(mag.status, "read_error") == 0)) {
    half = kLedImuErrorHalfMs;
  } else if (!imu.present && !mag.present) {
    digitalWrite(ESP32_LED_IMU_PIN, LOW);
    return;
  }

  if (now_ms - last_imu_led_ms_ >= half) {
    last_imu_led_ms_ = now_ms;
    imu_led_on_ = !imu_led_on_;
    digitalWrite(ESP32_LED_IMU_PIN, imu_led_on_ ? HIGH : LOW);
  }
}

void SensorApp::updateGpsLed(const unsigned long now_ms) {
#if !ESP32_GPS_ENABLED
  digitalWrite(ESP32_LED_GPS_PIN, LOW);
  return;
#else
  const GpsStatus& gps = gps_.status();

  if (gps.has_fix) {
    digitalWrite(ESP32_LED_GPS_PIN, HIGH);
    gps_led_on_ = true;
    return;
  }

  if (gps_.fixAcquireMs() > 0 && (now_ms - gps_.fixAcquireMs()) < kLedGpsFixPulseWindowMs) {
    if (now_ms - last_gps_led_ms_ >= kLedGpsFixPulseHalfMs) {
      last_gps_led_ms_ = now_ms;
      gps_led_on_ = !gps_led_on_;
      digitalWrite(ESP32_LED_GPS_PIN, gps_led_on_ ? HIGH : LOW);
    }
    return;
  }

  unsigned long half = kLedGpsNoBytesHalfMs;
  if (gps_.recentBytes(now_ms)) {
    half = kLedGpsBytesHalfMs;
  } else if (gps.rx_bytes == 0) {
    digitalWrite(ESP32_LED_GPS_PIN, LOW);
    return;
  }

  if (now_ms - last_gps_led_ms_ >= half) {
    last_gps_led_ms_ = now_ms;
    gps_led_on_ = !gps_led_on_;
    digitalWrite(ESP32_LED_GPS_PIN, gps_led_on_ ? HIGH : LOW);
  }
#endif
}

void SensorApp::emitBoot() {
  JsonDocument doc;
  doc["t"] = "esp32_boot";
  JsonObject p = doc["p"].to<JsonObject>();
  p["node_id"] = ESP32_NODE_ID;
  p["fw"] = ESP32_FW_VERSION;
  p["board"] = "esp32-wroom";
  p["module"] = "Troyka-10-DOF-v2";
  p["gps_enabled"] = ESP32_GPS_ENABLED;
  p["depth_enabled"] = ESP32_DEPTH_ENABLED;
  p["sda_pin"] = ESP32_I2C_SDA_PIN;
  p["scl_pin"] = ESP32_I2C_SCL_PIN;
  p["gps_rx_pin"] = ESP32_GPS_RX_PIN;
  p["gps_tx_pin"] = ESP32_GPS_TX_PIN;
  p["depth_trig_pin"] = ESP32_DEPTH_TRIG_PIN;
  p["depth_echo_pin"] = ESP32_DEPTH_ECHO_PIN;
  p["depth_mode"] = "trig_echo";
  p["led_imu_pin"] = ESP32_LED_IMU_PIN;
  p["led_gps_pin"] = ESP32_LED_GPS_PIN;
  p["navbus_enabled"] = ESP32_NAVBUS_ENABLED;
  p["navbus_tx_pin"] = ESP32_NAVBUS_TX_PIN;
  p["navbus_rx_pin"] = ESP32_NAVBUS_RX_PIN;
  p["navbus_baud"] = ESP32_NAVBUS_BAUD;
  p["nav_id"] = ESP32_NAV_ID;
  sendJsonDoc(doc, stats_);
}

void SensorApp::emitHelp() {
  JsonDocument doc;
  doc["t"] = "esp32_help";
  JsonArray cmds = doc["p"]["commands"].to<JsonArray>();
  cmds.add("help");
  cmds.add("mag_init");
  cmds.add("mag_status");
  cmds.add("imu");
  cmds.add("i2c_scan");
  cmds.add("i2c_debug");
  cmds.add("sensor_status_once");
  cmds.add("mag_raw_on");
  cmds.add("mag_raw_off");
  cmds.add("gps");
  cmds.add("gps_raw_on");
  cmds.add("gps_raw_off");
  cmds.add("depth");
  cmds.add("depth_status");
  cmds.add("reset_stats");
  sendJsonDoc(doc, stats_);
}

void SensorApp::dispatchCommand(const char* cmd) {
  strlcpy(stats_.last_command, cmd, sizeof(stats_.last_command));

  if (strEqI(cmd, "help")) {
    emitHelp();
    return;
  }
  if (strEqI(cmd, "reset_stats")) {
    magnetometer_.resetStats();
    gps_.resetStats();
    depth_.resetStats();
    imu_.resetStats();
    emitSensorStatusOnce();
    emitGpsStatusOnce();
    emitDepthStatusOnce();
    return;
  }
  if (strEqI(cmd, "mag_raw_on")) {
    mag_raw_enabled_ = true;
    return;
  }
  if (strEqI(cmd, "mag_raw_off")) {
    mag_raw_enabled_ = false;
    return;
  }
  if (strEqI(cmd, "gps_raw_on")) {
    gps_.setRawEcho(true);
    gps_raw_enabled_ = true;
    return;
  }
  if (strEqI(cmd, "gps_raw_off")) {
    gps_.setRawEcho(false);
    gps_raw_enabled_ = false;
    return;
  }
  if (strEqI(cmd, "gps")) {
    emitGpsStatusOnce();
    return;
  }
  if (strEqI(cmd, "depth") || strEqI(cmd, "depth_status")) {
    updateDepth(millis());
    emitDepthStatusOnce();
    return;
  }
  if (strEqI(cmd, "i2c_debug")) {
    magnetometer_.ensureBus();
    uint8_t found[16] = {};
    uint8_t sda = 0;
    uint8_t scl = 0;
    const size_t count = magnetometer_.rawI2cScan(found, sizeof(found), &sda, &scl);
    JsonDocument doc;
    doc["t"] = "esp32_i2c_debug";
    JsonObject p = doc["p"].to<JsonObject>();
    p["bus"] = kEsp32I2cBusName;
    p["sda_pin"] = ESP32_I2C_SDA_PIN;
    p["scl_pin"] = ESP32_I2C_SCL_PIN;
    p["sda_idle"] = sda;
    p["scl_idle"] = scl;
    p["count"] = count;
    JsonArray addrs = p["ack_addrs"].to<JsonArray>();
    for (size_t i = 0; i < count; ++i) {
      char buf[8];
      snprintf(buf, sizeof(buf), "0x%02X", found[i]);
      addrs.add(buf);
    }
    sendJsonDoc(doc, stats_);
    return;
  }
  if (strEqI(cmd, "i2c_scan")) {
    magnetometer_.ensureBus();
    uint8_t found[16] = {};
    const size_t count = magnetometer_.scanAllAddresses(found, sizeof(found));
    JsonDocument doc;
    doc["t"] = "esp32_i2c_scan";
    JsonObject p = doc["p"].to<JsonObject>();
    JsonArray addrs = p["addrs"].to<JsonArray>();
    for (size_t i = 0; i < count; ++i) {
      char buf[8];
      snprintf(buf, sizeof(buf), "0x%02X", found[i]);
      addrs.add(buf);
    }
    p["count"] = count;
    p["sda_pin"] = ESP32_I2C_SDA_PIN;
    p["scl_pin"] = ESP32_I2C_SCL_PIN;
    sendJsonDoc(doc, stats_);
    return;
  }
  if (strEqI(cmd, "imu") || strEqI(cmd, "mag_init") || strEqI(cmd, "mag_status") ||
      strEqI(cmd, "sensor_status_once")) {
    restartMagDetect(150);
    if (mag_inited_ && magnetometer_.isAvailable()) {
      updateMag(millis());
    }
    updateImu(millis());
    emitSensorStatusOnce();
    return;
  }
}

void SensorApp::handleCommandLine(const char* line) {
  while (*line == ' ' || *line == '\t') ++line;
  if (*line == 0) return;
  ++stats_.rx_lines;
  dispatchCommand(line);
}

void SensorApp::loop() {
  const unsigned long now_ms = millis();
  requestMagInit();
  advanceMagScan(5);
  updateMag(now_ms);
  updateImu(now_ms);
  updateDepth(now_ms);
#if ESP32_GPS_ENABLED
  gps_.poll(this);
#endif
  maybeEmitPeriodic(now_ms);
  navbus_.update(now_ms, gps_, imu_.status());
  updateImuLed(now_ms);
  updateGpsLed(now_ms);

  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      if (cmd_len_ > 0) {
        cmd_buf_[cmd_len_] = '\0';
        handleCommandLine(cmd_buf_);
        cmd_len_ = 0;
      }
      continue;
    }
    if (cmd_len_ + 1 < sizeof(cmd_buf_)) {
      cmd_buf_[cmd_len_++] = c;
    }
  }
}
