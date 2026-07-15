#include "sensor_app.h"

#include "sensor_config.h"

#include <ArduinoJson.h>

#ifndef LED_BUILTIN
#define LED_BUILTIN 25
#endif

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

}  // namespace

void SensorApp::setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  for (int i = 0; i < 6; i++) {
    digitalWrite(LED_BUILTIN, HIGH);
    delay(80);
    digitalWrite(LED_BUILTIN, LOW);
    delay(80);
  }
  led_on_ = false;
  const unsigned long boot_ms = millis();
  last_led_ms_ = boot_ms;
  last_status_ms_ = boot_ms;
  last_raw_ms_ = boot_ms;
  stats_.boot_ms = boot_ms;
  serial_.begin(0);
  protocol_.resetMid();
}

void SensorApp::requestMagInit() {
  if (mag_inited_) return;
  if (!mag_scan_active_) {
    mag_scan_active_ = true;
    magnetometer_.startDetect();
  }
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

void SensorApp::emitSensorStatusOnce(const bool to_usb) {
  JsonDocument doc;
  protocol_.emitSensorStatus(doc, magnetometer_.status(), millis() - stats_.boot_ms);
  if (to_usb) {
    serial_.sendJsonToUsb(doc, stats_);
  } else {
    serial_.sendJsonToCmd(doc, stats_);
  }
}

void SensorApp::maybeEmitPeriodic(const unsigned long now_ms) {
  if (now_ms - last_status_ms_ >= PICO2_SENSOR_STATUS_INTERVAL_MS) {
    last_status_ms_ = now_ms;
    serial_.ensureCmdUart();
    emitSensorStatusOnce(false);
  }
  if (raw_enabled_ && now_ms - last_raw_ms_ >= PICO2_MAG_RAW_INTERVAL_MS) {
    last_raw_ms_ = now_ms;
    JsonDocument doc;
    protocol_.emitMagRaw(doc, magnetometer_.status());
    serial_.sendJsonToUsb(doc, stats_);
  }
}

void SensorApp::updateLed(const unsigned long now_ms) {
  if (now_ms - last_led_ms_ >= kLedHalfPeriodMs) {
    last_led_ms_ = now_ms;
    led_on_ = !led_on_;
    digitalWrite(LED_BUILTIN, led_on_ ? HIGH : LOW);
  }
}

void SensorApp::loop() {
  const unsigned long now = millis();
  updateLed(now);
  serial_.pollCommands(*this);
  if (mag_inited_) {
    updateMag(now);
    maybeEmitPeriodic(now);
  }
  updateLed(now);
}

void SensorApp::handleCommand(const char* cmd) {
  if (!cmd || !cmd[0]) return;
  if (strEqI(cmd, "help")) {
    JsonDocument doc;
    protocol_.emitHelp(doc);
    serial_.sendJsonToUsb(doc, stats_);
    return;
  }
  if (strEqI(cmd, "i2c_debug") || strEqI(cmd, "i2c_raw_scan")) {
    magnetometer_.startDetect();  // re-init bus
    uint8_t found[32] = {};
    uint8_t sda_level = 0;
    uint8_t scl_level = 0;
    const size_t count = magnetometer_.rawI2cScan(found, sizeof(found), &sda_level, &scl_level);
    JsonDocument doc;
    doc["v"] = 1;
    doc["src"] = kPico2Src;
    doc["t"] = "pico_i2c_debug";
    JsonObject p = doc["p"].to<JsonObject>();
    p["bus"] = kPico2I2cBusName;
    p["sda_pin"] = PICO2_I2C_SDA_PIN;
    p["scl_pin"] = PICO2_I2C_SCL_PIN;
    p["sda_idle"] = sda_level;
    p["scl_idle"] = scl_level;
    p["count"] = count;
    JsonArray addrs = p["ack_addrs"].to<JsonArray>();
    for (size_t i = 0; i < count; ++i) {
      char buf[8];
      snprintf(buf, sizeof(buf), "0x%02X", found[i]);
      addrs.add(buf);
    }
    serial_.sendJsonToUsb(doc, stats_);
    return;
  }
  if (strEqI(cmd, "i2c_scan")) {
    magnetometer_.startDetect();  // re-init bus
    uint8_t found[16] = {};
    const size_t count = magnetometer_.scanAllAddresses(found, sizeof(found));
    JsonDocument doc;
    doc["v"] = 1;
    doc["src"] = kPico2Src;
    doc["t"] = "pico_i2c_scan";
    JsonObject p = doc["p"].to<JsonObject>();
    JsonArray addrs = p["addrs"].to<JsonArray>();
    for (size_t i = 0; i < count; ++i) {
      char buf[8];
      snprintf(buf, sizeof(buf), "0x%02X", found[i]);
      addrs.add(buf);
    }
    p["count"] = count;
    p["bus"] = kPico2I2cBusName;
    p["sda_pin"] = PICO2_I2C_SDA_PIN;
    p["scl_pin"] = PICO2_I2C_SCL_PIN;
    if (count > 6) p["bus_fault"] = true;
    serial_.sendJsonToUsb(doc, stats_);
    return;
  }
  if (strEqI(cmd, "mag_init") || strEqI(cmd, "mag_status") || strEqI(cmd, "sensor_status_once")) {
    requestMagInit();
    advanceMagScan(150);
    if (mag_inited_ && magnetometer_.isAvailable()) {
      updateMag(millis());
    }
    emitSensorStatusOnce(true);
    return;
  }
  if (strEqI(cmd, "mag_raw_on")) {
    raw_enabled_ = true;
    return;
  }
  if (strEqI(cmd, "mag_raw_off")) {
    raw_enabled_ = false;
    return;
  }
}
