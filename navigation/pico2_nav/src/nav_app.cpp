#include "nav_app.h"

#include "nav_config.h"

#include <ArduinoJson.h>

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

#ifndef LED_BUILTIN
#define LED_BUILTIN 25
#endif

void NavApp::setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  stats_.boot_ms = millis();
  stats_.internal_error = false;

  serial_.begin(kSerialWaitMs);
  sensors_.begin();
  if (!gps_.begin()) {
    stats_.internal_error = true;
    strlcpy(stats_.last_error, "gps_init_failed", sizeof(stats_.last_error));
  }
  protocol_.resetMid();

  JsonDocument boot;
  protocol_.emitBoot(boot);
  emit(boot);
}

void NavApp::loop() {
  const unsigned long now = millis();
  gps_.poll(this);
  sensors_.update(now);
  serial_.pollCommands(*this);
  maybeEmitPeriodic(now);
  updateLed(now);
}

bool NavApp::emit(const JsonDocument& doc) {
  return serial_.sendJson(doc, stats_);
}

NavStatusFlags NavApp::mergedStatusFlags() const {
  return gps_.statusFlags();
}

NavSensorSnapshot NavApp::mergedSensorSnapshot() const {
  NavSensorSnapshot snap = sensors_.snapshot();
  gps_.fillSensorSnapshot(snap);
  return snap;
}

void NavApp::maybeEmitPeriodic(unsigned long now_ms) {
  if (now_ms - last_hb_ms_ >= kNavHbIntervalMs) {
    last_hb_ms_ = now_ms;
    JsonDocument doc;
    protocol_.emitHeartbeat(doc, stats_);
    emit(doc);
  }
  if (now_ms - last_status_ms_ >= kNavStatusIntervalMs) {
    last_status_ms_ = now_ms;
    JsonDocument doc;
    protocol_.emitStatus(doc, stats_, mergedStatusFlags());
    emit(doc);
  }
  if (now_ms - last_gps_status_ms_ >= kNavGpsStatusIntervalMs) {
    last_gps_status_ms_ = now_ms;
    JsonDocument doc;
    protocol_.emitGpsStatus(doc, gps_.status());
    emit(doc);
  }
  if (now_ms - last_sensor_ms_ >= kNavSensorIntervalMs) {
    last_sensor_ms_ = now_ms;
    JsonDocument doc;
    protocol_.emitSensor(doc, mergedSensorSnapshot());
    emit(doc);
  }
  if (now_ms - last_obstacle_ms_ >= kNavObstacleIntervalMs) {
    last_obstacle_ms_ = now_ms;
    JsonDocument doc;
    protocol_.emitObstacleSummary(doc, sensors_.obstacleSummary());
    emit(doc);
  }
}

void NavApp::updateLed(unsigned long now_ms) {
  unsigned long half_period = kLedSlowHalfPeriodMs;

  if (stats_.internal_error) {
    half_period = kLedErrorHalfPeriodMs;
  } else if (gps_.fixAcquireMs() > 0 && (now_ms - gps_.fixAcquireMs()) < kLedFixPulseWindowMs) {
    half_period = kLedFixPulseHalfPeriodMs;
  } else if (gps_.recentBytes(now_ms)) {
    half_period = kLedNormalHalfPeriodMs;
  }

  if (now_ms - last_led_toggle_ms_ >= half_period) {
    last_led_toggle_ms_ = now_ms;
    led_on_ = !led_on_;
    digitalWrite(LED_BUILTIN, led_on_ ? HIGH : LOW);
  }
}

void NavApp::handleCommand(const char* cmd) {
  if (!cmd || !cmd[0]) return;
  ++stats_.command_count;
  strlcpy(stats_.last_command, cmd, sizeof(stats_.last_command));

  if (strEqI(cmd, "help")) {
    JsonDocument doc;
    protocol_.emitHelp(doc);
    emit(doc);
    return;
  }
  if (strEqI(cmd, "status")) {
    sendStatusNow();
    return;
  }
  if (strEqI(cmd, "ping")) {
    sendPong("debug-ping");
    return;
  }
  if (strEqI(cmd, "gps")) {
    sendGpsStatusNow();
    return;
  }
  if (strEqI(cmd, "gps_raw_on")) {
    gps_.setRawEcho(true);
    sendGpsStatusNow();
    return;
  }
  if (strEqI(cmd, "gps_raw_off")) {
    gps_.setRawEcho(false);
    sendGpsStatusNow();
    return;
  }
  if (strEqI(cmd, "reset_stats")) {
    resetStats();
    sendStatusNow();
    return;
  }

  strlcpy(stats_.last_error, "unknown_command", sizeof(stats_.last_error));
  JsonDocument doc;
  protocol_.emitError(doc, "unknown_command");
  emit(doc);
}

void NavApp::resetStats() {
  const unsigned long boot = stats_.boot_ms;
  stats_ = NavStats{};
  stats_.boot_ms = boot;
  stats_.internal_error = false;
  gps_.resetStats();
  protocol_.resetMid();
}

void NavApp::sendStatusNow() {
  JsonDocument doc;
  protocol_.emitStatus(doc, stats_, mergedStatusFlags());
  emit(doc);
}

void NavApp::sendGpsStatusNow() {
  JsonDocument doc;
  protocol_.emitGpsStatus(doc, gps_.status());
  emit(doc);
}

void NavApp::sendPong(const char* ack_mid) {
  JsonDocument doc;
  protocol_.emitPong(doc, ack_mid);
  emit(doc);
}

void NavApp::emitGpsRaw(const char* line) {
  if (!line || !line[0]) return;
  JsonDocument doc;
  protocol_.emitGpsRaw(doc, line);
  emit(doc);
}
