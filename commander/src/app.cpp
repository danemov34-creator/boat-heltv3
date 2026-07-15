#include "app.h"

#include <WiFi.h>

#include "control_inventory.h"
#include "hardware_config.h"
#include "pico2_sensor_config.h"
#include "pico2_sensor_types.h"
#include "protocol_constants.h"
#include "protocol_types.h"
#include "vehicle_identity.h"
#include "web_server.h"

namespace {
App* g_app = nullptr;
WebServerManager g_web;

const char* nsuAckMid(const JsonDocument& doc) {
  const char* ack = doc["ack"] | "";
  return (ack && ack[0]) ? ack : protocolGetMid(doc);
}

const char* docHardwareUid(const JsonDocument& doc) {
  const char* hid = doc["hid"] | doc["hardware_uid"] | "";
  if (hid[0]) return hid;
  JsonObjectConst p = doc["p"].as<JsonObjectConst>();
  return p["hardware_uid"] | "";
}

void onButtonShort() {
  if (g_app) g_app->cycleDisplayPage();
}

void onButtonLong() {
  if (!g_app) return;
  if (g_app->isAccessPointActive()) {
    g_app->stopAccessPoint();
  } else {
    g_app->startAccessPoint();
  }
}

void onButtonSafe() {
  if (!g_app) return;
  g_app->activateSafeMode();
  if (!g_app->isAccessPointActive()) g_app->startAccessPoint();
}
}  // namespace

void App::init() {
  g_app = this;
  boot_ms_ = millis();
  pinMode(kVextPin, OUTPUT);
  digitalWrite(kVextPin, LOW);
  Serial.begin(kUsbBaud);
  delay(100);
  logger_.begin();
  logger_.info("boot", kDeviceName);
  display_.begin(kOledSdaPin, kOledSclPin, kOledRstPin, kVextPin);
  display_.showBoot(kRole, "LoRa init...");
  indicators_.begin(&display_, kExternalLedSystemPin, kExternalLedLinkPin, kUseExternalLeds,
                    kLedActiveHigh);
  if (!lora_.begin(&logger_)) {
    display_.showBoot(kRole, "LoRa FAIL");
  } else {
    lora_.setLineHandler([this](const String& line, const int rssi, const float snr) {
      onLoraLine(line, rssi, snr);
    });
  }
  button_.begin(kOnboardButtonPin, kUseExternalServiceButton ? kExternalServiceButtonPin : -1);
  button_.setTiming(kButtonDebounceMs, kButtonLongPressMs, kButtonSafeModeMs);
  button_.onShortPress(onButtonShort);
  button_.onLongPress(onButtonLong);
  button_.onVeryLongPress(onButtonSafe);
  WiFi.mode(WIFI_MODE_NULL);
  loadVehicleIdentity();
  loadPersistentBind();
  fc_mavlink_.begin(&logger_);
  gps_uart_.begin(&logger_);
  pico2_sensor_.begin(&logger_);
  navbus_.begin(&logger_);
  bench_.begin(&logger_, &fc_mavlink_);
  display_.showBoot(kRole, effectiveSrcId());
  logger_.info("boot", "CMD ready");
}

void App::update() {
  button_.update();
  lora_.update();
  indicators_.updateBlink(millis());
  updateControlTimeout();
  updateFailsafe();

  static unsigned long last_hb = 0;
  static bool hb_ready = false;
  const unsigned long now = millis();
  if (!hb_ready) {
    if (now - boot_ms_ >= kVehicleHeartbeatPhaseMs) {
      hb_ready = true;
      last_hb = now;
      sendVehicleHeartbeat();
    }
  } else if (now - last_hb >= kVehicleHeartbeatIntervalMs) {
    last_hb = now;
    sendVehicleHeartbeat();
  }

  protocol_.setConnected(isTransmitterConnected());
  protocol_.updateLinkHealth(now);
  updateLinkHistorySample();
  fc_mavlink_.update(now);
  gps_uart_.update(now);
  pico2_sensor_.update(now);
  navbus_.update(now);
  bench_.update(now);
  usb_monitor_.poll(*this);
  maybeSendIdentityUnknown();
  updateIndicators();
  updateDisplay();

  if (ap_active_) {
    g_web.loop();
    if (ap_auto_stop_timeout_ms_ > 0 && getAccessPointAutoStopRemainingMs() == 0) stopAccessPoint();
  }
}

bool App::isTransmitterConnected() const {
  return last_tx_rx_ms_ > 0 && (millis() - last_tx_rx_ms_) < kTxLostTimeoutMs;
}

String App::buildApSsid() const {
  char buffer[32];
  snprintf(buffer, sizeof(buffer), "%s_%04X", kApSsidPrefix,
           static_cast<uint16_t>(ESP.getEfuseMac() & 0xFFFF));
  return String(buffer);
}

bool App::startAccessPoint() {
  if (ap_active_) return true;
  ap_active_ = true;
  WiFi.mode(WIFI_AP);
  const String ssid = buildApSsid();
  if (!WiFi.softAP(ssid.c_str(), kDefaultApPassword)) {
    ap_active_ = false;
    WiFi.mode(WIFI_MODE_NULL);
    return false;
  }
  ap_started_ms_ = millis();
  if (!g_web.begin(this)) {
    stopAccessPoint();
    return false;
  }
  indicators_.setState(IndicatorState::kApEnabled, true);
  return true;
}

void App::stopAccessPoint() {
  if (!ap_active_) return;
  g_web.stop();
  WiFi.softAPdisconnect(true);
  ap_active_ = false;
  ap_started_ms_ = 0;
  WiFi.mode(WIFI_MODE_NULL);
  indicators_.setState(IndicatorState::kApEnabled, false);
}

unsigned long App::getAccessPointUptimeMs() const {
  return ap_active_ && ap_started_ms_ ? millis() - ap_started_ms_ : 0;
}

unsigned long App::getAccessPointAutoStopRemainingMs() const {
  if (!ap_active_ || !ap_auto_stop_timeout_ms_ || !ap_started_ms_) return 0;
  const unsigned long elapsed = millis() - ap_started_ms_;
  return elapsed >= ap_auto_stop_timeout_ms_ ? 0 : ap_auto_stop_timeout_ms_ - elapsed;
}

void App::setAccessPointAutoStopTimeoutMs(const unsigned long timeout_ms) {
  ap_auto_stop_timeout_ms_ = timeout_ms;
  if (ap_active_) ap_started_ms_ = millis();
}

void App::cycleDisplayPage() {
  display_page_ = (display_page_ + 1) % 2;
  logger().info("button", display_page_ == 0 ? "Display page 1" : "Display page 2");
}

void App::activateSafeMode() {
  safe_mode_ = true;
  indicators_.setState(IndicatorState::kSafeMode, true);
  logger_.warn("system", "Safe mode");
}

bool App::sendJsonLine(JsonDocument& doc, const char* type_hint, const bool requires_ack) {
  String line;
  if (serializeJson(doc, line) == 0) return false;
  if (line.length() > kMaxLoraPacketBytes) {
    protocol_.onDroppedOversizedTx(type_hint, line.length());
    return false;
  }
  if (!lora_.sendLine(line, type_hint)) return false;
  protocol_.onTx(type_hint, line.length());
  logger_.info("lora_tx", type_hint ? type_hint : "msg");
  return true;
}

void App::sendAck(const char* ack_mid, const bool ok) {
  JsonDocument ack;
  ack["v"] = 1;
  ack["t"] = "ack";
  ack["mid"] = String("boat-ack-") + String(millis());
  ack["ack"] = ack_mid;
  ack["ok"] = ok;
  ack["from"] = vehicle_id_;
  sendJsonLine(ack, "ack", false);
}

void App::sendVehicleHeartbeat() {
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "veh_hb";
  doc["seq"] = ++cmd_seq_;
  doc["mid"] = String("boat-") + String(cmd_seq_);
  doc["ts"] = millis();
  doc["vid"] = vehicle_id_;
  doc["nid"] = node_id_;
  doc["hid"] = identity_record_.hardware_uid;
  doc["ids"] = vehicleIdentityStateToString(identity_record_.identity_state);
  doc["bind"] = cmd_bound_;
  if (cmd_bound_) doc["btx"] = bound_tx_id_;
  if (bind_epoch_ > 0) doc["bep"] = bind_epoch_;
  doc["safe"] = safe_mode_;
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  if (fc.enabled) {
    doc["fc"] = fc.connected;
    doc["fca"] = fc.heartbeat_age_ms;
    doc["arm"] = fc.armed;
    doc["mode"] = fc.custom_mode;
    if (fc.battery_voltage_v > 0.0f) doc["bat"] = fc.battery_voltage_v;
    else if (fc.battery_remaining_pct >= 0) doc["bat"] = fc.battery_remaining_pct;
    doc["gps"] = fc.gps_fix_type;
    doc["sats"] = fc.gps_sats;
  }
  navbus_.fillHeartbeatCompact(doc["n"].to<JsonObject>());
  sendJsonLine(doc, "veh_hb", false);
}

void App::sendPong(const char* reply_to, const char* nsu_mid, const int rssi, const float snr) {
  JsonDocument pong;
  pong["v"] = 1;
  pong["t"] = "pong";
  pong["mid"] = String("boat-pong-") + String(millis());
  pong["reply_to"] = reply_to;
  pong["ts"] = millis();
  pong["vid"] = vehicle_id_;
  pong["ok"] = true;
  if (nsu_mid && nsu_mid[0]) pong["nsu_mid"] = nsu_mid;
  pong["rssi"] = rssi;
  pong["snr"] = snr;
  if (sendJsonLine(pong, "pong", false)) protocol_.onPongSent();
}

void App::sendRangeAck(const char* ack_mid, const uint32_t seq, const int rssi, const float snr) {
  JsonDocument ra;
  ra["v"] = 1;
  ra["t"] = "rng_ack";
  ra["mid"] = String("boat-rng-") + String(seq);
  ra["ack"] = ack_mid;
  ra["seq"] = seq;
  ra["ts"] = millis();
  ra["rssi"] = rssi;
  ra["snr"] = snr;
  sendJsonLine(ra, "rng_ack", false);
  ++range_rx_count_;
}

void App::sendTestHeartbeat() { sendVehicleHeartbeat(); }

bool App::sendRawTest(String& error_out) {
  JsonDocument raw;
  raw["v"] = 1;
  raw["t"] = "raw";
  raw["mid"] = String("cmd-raw-") + String(millis());
  raw["ts"] = millis();
  raw["txt"] = "CMD_RAW_TEST";
  if (!sendJsonLine(raw, "raw", false)) {
    error_out = "send failed";
    return false;
  }
  protocol_.onRawTx();
  return true;
}

void App::resetProtocolStats() {
  protocol_.resetStats();
  lora_.resetStats();
  dedupe_.reset();
}

void App::applyLoraMcToFc_(const JsonDocument& doc) {
  if (!kLoraMcToFcEnabled) return;
  const bool deadman = doc["deadman"] | false;
  if (!deadman) {
    fc_mavlink_.sendManualControl(0, 0, 0, 0, 0);
    return;
  }
  int thr = doc["thr"] | 0;
  int str = doc["str"] | 0;
  if (thr > 1000) thr = 1000;
  if (thr < -1000) thr = -1000;
  if (str > 1000) str = 1000;
  if (str < -1000) str = -1000;
  uint16_t z = 0;
  if (thr > 0) {
    z = static_cast<uint16_t>(thr);
    if (z > kLoraMcThrottleCap) z = kLoraMcThrottleCap;
  }
  const int16_t y = static_cast<int16_t>(str);
  if (!fc_mavlink_.sendManualControl(0, y, z, 0, 0)) {
    logger_.warn("control", "mc_to_fc failed");
  }
}

void App::updateControlTimeout() {
  if (last_control_ms_ == 0) {
    control_timeout_ = false;
    return;
  }
  const bool was_active = manual_control_enabled_ && !control_timeout_;
  control_timeout_ = (millis() - last_control_ms_) > kManualControlTimeoutMs;
  if (control_timeout_) {
    last_stop_reason_ = "control_timeout";
    manual_control_enabled_ = false;
    if (was_active && kLoraMcToFcEnabled) {
      fc_mavlink_.sendManualControl(0, 0, 0, 0, 0);
    }
  }
}

void App::updateFailsafe() {
  if (!isTransmitterConnected()) {
    if (!tx_lost_failsafe_) {
      tx_lost_failsafe_ = true;
      last_stop_reason_ = "tx_lost";
      protocol_.link_health_score = 0;
      logger_.warn("failsafe", "failsafe_triggered tx_lost");
    }
  } else {
    tx_lost_failsafe_ = false;
  }
}

void App::updateLinkHistorySample() {
  if (millis() - last_history_ms_ < 1000) return;
  last_history_ms_ = millis();
  LinkHistorySample s;
  s.timestamp_ms = millis();
  s.rssi = protocol_.rssi_last;
  s.snr = protocol_.snr_last;
  s.packet_loss_percent = protocol_.packet_loss_percent;
  s.link_health_score = protocol_.link_health_score;
  s.rx_count = lora_.rxCount();
  s.tx_count = lora_.txCount();
  s.last_seen_age_ms = last_tx_rx_ms_ > 0 ? millis() - last_tx_rx_ms_ : 0;
  link_history_.addSample(s);
}

void App::onLoraLine(const String& line, const int rssi, const float snr) {
  JsonDocument doc;
  if (deserializeJson(doc, line)) {
    protocol_.onParseError();
    logger_.warn("lora", "parse_error");
    return;
  }
  const char* mid = protocolGetMid(doc);
  const char* type = protocolGetType(doc);
  const bool is_ping = type && strcmp(type, "ping") == 0;
  if (mid && mid[0] && !is_ping && dedupe_.isDuplicate(mid)) {
    logger_.info("lora", "duplicate_message");
    if (protocolTypeIs(doc, "stop", "stop_control")) sendAck(mid, true);
    return;
  }
  if (mid && mid[0] && !is_ping) dedupe_.remember(mid);
  handleIncomingJson(doc, rssi, snr);
}

void App::handleIncomingJson(JsonDocument& doc, const int rssi, const float snr) {
  const char* type = protocolGetType(doc);
  protocol_.onRx(type, strlen(type), rssi, snr);
  logger_.info("lora_rx", type);

  if (protocolTypeIs(doc, "bind_req", nullptr)) {
    handleBindRequest(doc);
    return;
  }

  if (protocolTypeIs(doc, "unbind_req", nullptr)) {
    handleUnbindRequest(doc);
    return;
  }

  if (protocolTypeIs(doc, "tx_hb", "tx_heartbeat")) {
    last_tx_rx_ms_ = millis();
    last_tx_id_ = doc["tx"] | "TX";
    protocol_.updateSeq(protocolGetSeq(doc));
    return;
  }

  if (protocolTypeIs(doc, "ping", nullptr)) {
    if (!messageTargetsThisDevice(doc)) return;
    protocol_.onPingReceived();
    sendPong(protocolGetMid(doc), doc["nsu_mid"] | "", rssi, snr);
    return;
  }

  if (protocolTypeIs(doc, "request_passport", nullptr) || protocolTypeIs(doc, "req_pp", nullptr)) {
    handleRequestPassport(doc, rssi, snr);
    return;
  }

  if (protocolTypeIs(doc, "request_status", nullptr) || protocolTypeIs(doc, "req_st", nullptr)) {
    if (!messageTargetsThisDevice(doc)) return;
    sendVehicleStatus(nsuAckMid(doc), rssi, snr);
    return;
  }

  if (protocolTypeIs(doc, "request_control_block_inventory", nullptr) ||
      protocolTypeIs(doc, "req_cbi", nullptr)) {
    if (!messageTargetsThisDevice(doc)) return;
    sendControlBlockInventory(nsuAckMid(doc));
    return;
  }

  if (protocolTypeIs(doc, "request_control_status", nullptr) ||
      protocolTypeIs(doc, "req_cst", nullptr)) {
    if (!messageTargetsThisDevice(doc)) return;
    sendControlStatusSnapshot(nsuAckMid(doc));
    return;
  }

  if (protocolTypeIs(doc, "provision_vehicle_identity", nullptr) ||
      protocolTypeIs(doc, "prov_id", nullptr)) {
    handleProvisionVehicleIdentity(doc);
    return;
  }

  if (protocolTypeIs(doc, "rng", nullptr)) {
    sendRangeAck(protocolGetMid(doc), protocolGetSeq(doc), rssi, snr);
    return;
  }

  if (protocolTypeIs(doc, "mc", "manual_control")) {
    if (!messageTargetsThisDevice(doc)) return;
    if (safe_mode_) {
      logger_.warn("control", "mc rejected safe_mode");
      return;
    }
    ++manual_control_count_;
    manual_control_enabled_ = true;
    last_throttle_ = doc["thr"] | 0;
    last_steering_ = doc["str"] | 0;
    last_mode_ = doc["mode"] | "manual";
    last_control_ms_ = millis();
    control_timeout_ = false;
    last_stop_reason_ = "";
    applyLoraMcToFc_(doc);
    return;
  }

  if (protocolTypeIs(doc, "stop", "stop_control")) {
    if (!messageTargetsThisDevice(doc)) return;
    ++cmd_stop_rx_count_;
    last_throttle_ = last_steering_ = 0;
    manual_control_enabled_ = false;
    last_stop_reason_ = doc["reason"] | "operator";
    last_control_ms_ = millis();
    control_timeout_ = false;
    if (kLoraMcToFcEnabled) {
      fc_mavlink_.sendManualControl(0, 0, 0, 0, 0);
    }
    sendAck(protocolGetMid(doc), true);
    logger_.warn("control", "stop_control ack sent");
    return;
  }

  if (protocolTypeIs(doc, "raw", "raw_test")) {
    protocol_.onRawRx(doc["txt"] | "");
    return;
  }

  protocol_.onUnknownType();
}

void App::updateIndicators() {
  if (isTransmitterConnected()) {
    indicators_.setState(IndicatorState::kLinkOk, true);
    indicators_.setState(IndicatorState::kLinkError, false);
  } else if (lora_.isReady()) {
    indicators_.setState(IndicatorState::kLinkOk, false);
    indicators_.setState(IndicatorState::kLinkError, true);
  }
}

void App::updateDisplay() {
  DisplayStatus st;
  st.role = kRole;
  st.link_ok = isTransmitterConnected();
  st.tx_seen = isTransmitterConnected();
  st.rssi = lora_.lastRssi();
  st.snr = lora_.lastSnr();
  st.ap_active = ap_active_;
  st.ap_clients = ap_active_ ? WiFi.softAPgetStationNum() : 0;
  st.ap_auto_stop_enabled = ap_auto_stop_timeout_ms_ > 0;
  st.ap_auto_stop_remaining_ms = ap_active_ ? getAccessPointAutoStopRemainingMs() : 0;
  st.ap_uptime_ms = getAccessPointUptimeMs();
  st.safe_mode = safe_mode_;
  st.oled_page = display_page_;
  st.link_health = protocol_.link_health_score;
  st.mc_received = manual_control_enabled_ && !control_timeout_;
  st.mc_throttle = control_timeout_ ? 0 : last_throttle_;
  st.mc_steering = control_timeout_ ? 0 : last_steering_;
  st.mock_only = !kLoraMcToFcEnabled;
  st.bound_vehicle = isIdentityAssigned() ? vehicle_id_.c_str() : "unknown";
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  st.fc_enabled = fc.enabled;
  st.fc_connected = fc.connected;
  st.fc_armed = fc.armed;
  st.fc_battery_v = fc.battery_voltage_v;
  st.fc_gps_fix = fc.gps_fix_type;
  st.fc_gps_sats = fc.gps_sats;
  const NavStatus& nav = navbus_.status();
  st.nav_enabled = nav.enabled;
  st.nav_connected = nav.connected;
  st.nav_gps_fix = nav.gps_fix;
  st.nav_imu_ok = nav.imu_ok;
  st.bench_active = bench_.status().active_test;
  st.ap_ssid = buildApSsid().c_str();
  st.safe_screen = safe_mode_ && ap_active_;
  display_.showStatus(st);
}

void App::getSystemStatusJson(JsonDocument& doc) const {
  doc["firmware_version"] = kFirmwareVersion;
  doc["role"] = kRole;
  doc["vehicle_id"] = vehicle_id_;
  doc["node_id"] = node_id_;
  doc["safe_mode"] = safe_mode_;
  doc["transmitter_connected"] = isTransmitterConnected();
  doc["tx_lost_failsafe"] = tx_lost_failsafe_;
  doc["mock_only"] = true;
  doc["ap_active"] = ap_active_;
  doc["ap_ssid"] = buildApSsid();
  JsonDocument protoDoc;
  protocol_.toJson(protoDoc);
  doc["protocol"].set(protoDoc);
}

void App::getPassportJson(JsonDocument& doc) const {
  doc["firmware_version"] = kFirmwareVersion;
  doc["role"] = kRole;
  doc["vehicle_id"] = isIdentityAssigned() ? vehicle_id_ : "";
  doc["node_id"] = node_id_;
  doc["identity_state"] = vehicleIdentityStateToString(identity_record_.identity_state);
  doc["hardware_uid"] = identity_record_.hardware_uid;
  doc["display_name"] = identity_record_.display_name;
  doc["device_name"] = kDeviceName;
  doc["mock_only"] = true;
  doc["manual_control_enabled"] = false;
  doc["ap_ssid_prefix"] = kApSsidPrefix;
  JsonObject p = doc["passport"].to<JsonObject>();
  fillPassportPayload(p, lora_.lastRssi(), lora_.lastSnr());
}

void App::getRadioJson(JsonDocument& doc) const {
  JsonDocument loraDoc;
  lora_.getStatusJson(loraDoc);
  doc["lora"].set(loraDoc);
  doc["transmitter_connected"] = isTransmitterConnected();
  doc["range_rx_count"] = range_rx_count_;
  JsonDocument protoDoc;
  protocol_.toJson(protoDoc);
  doc["protocol"].set(protoDoc);
}

void App::getProtocolJson(JsonDocument& doc) const {
  doc["name"] = "json_lines_v0.3";
  JsonDocument stateDoc;
  protocol_.toJson(stateDoc);
  doc["state"].set(stateDoc);
  doc["duplicate_count"] = dedupe_.duplicate_count;
  doc["cmd_manual_control_rx_count"] = manual_control_count_;
  doc["cmd_stop_rx_count"] = cmd_stop_rx_count_;
}

void App::getManualControlJson(JsonDocument& doc) const {
  const unsigned long age = last_control_ms_ > 0 ? millis() - last_control_ms_ : 0;
  const bool neutral = control_timeout_;
  doc["mock_only"] = true;
  doc["manual_control_received"] = manual_control_count_ > 0;
  doc["manual_control_count"] = manual_control_count_;
  doc["manual_control_enabled"] = manual_control_enabled_ && !neutral;
  doc["last_throttle"] = neutral ? 0 : last_throttle_;
  doc["last_steering"] = neutral ? 0 : last_steering_;
  doc["last_mode"] = last_mode_;
  doc["last_control_ms"] = last_control_ms_;
  doc["last_control_age_ms"] = age;
  doc["control_age_ms"] = age;
  doc["control_timeout"] = control_timeout_;
  doc["last_stop_reason"] = last_stop_reason_;
  doc["motor_output"] = false;
  doc["servo_output"] = false;
  doc["cmd_manual_control_rx_count"] = manual_control_count_;
  doc["cmd_stop_rx_count"] = cmd_stop_rx_count_;
}

void App::getLinkHistoryJson(JsonDocument& doc) const { link_history_.toJson(doc); }

void App::getFcStatusJson(JsonDocument& doc) const { fc_mavlink_.toJson(doc); }

void App::getArduStatusJson(JsonDocument& doc) const { fc_mavlink_.getArduStatusJson(doc); }

void App::getArduParamsJson(JsonDocument& doc, const char* group) const {
  fc_mavlink_.getArduParamsJson(doc, group);
}

bool App::arduFetchParams(String& error) { return fc_mavlink_.requestParamList(error); }

bool App::arduRequestParam(const char* id, String& error) {
  return fc_mavlink_.requestParamByName(id, error);
}

bool App::arduSetParam(const char* id, const float value, const int type, String& error) {
  return fc_mavlink_.setParam(id, value, type, error);
}

bool App::arduSaveParams(const char* confirm, String& error) {
  if (!confirm || strcmp(confirm, "SAVE_PARAMS") != 0) {
    error = "confirm_required_SAVE_PARAMS";
    return false;
  }
  return fc_mavlink_.saveParams(error);
}

bool App::arduStartStreams(String& error) { return fc_mavlink_.startArduStreams(error); }

bool App::arduApplyRadioCalibration(JsonDocument& body, String& error) {
  if (!fc_mavlink_.status().connected) {
    error = "fc_not_connected";
    return false;
  }
  JsonArrayConst chans = body["channels"].as<JsonArrayConst>();
  if (chans.isNull() || chans.size() == 0) {
    error = "channels_required";
    return false;
  }
  int applied = 0;
  for (JsonObjectConst c : chans) {
    const int ch = c["ch"] | 0;
    if (ch < 1 || ch > 16) continue;
    const int amin = c["min"] | 0;
    const int amax = c["max"] | 0;
    const int trim = c["trim"] | 0;
    if (amin < 800 || amax > 2200 || amin >= amax) {
      error = String("bad_range_ch") + String(ch);
      return false;
    }
    char name[17];
    snprintf(name, sizeof(name), "RC%d_MIN", ch);
    if (!fc_mavlink_.setParam(name, static_cast<float>(amin), 9, error)) return false;
    delay(30);
    snprintf(name, sizeof(name), "RC%d_MAX", ch);
    if (!fc_mavlink_.setParam(name, static_cast<float>(amax), 9, error)) return false;
    delay(30);
    const int t = trim > 0 ? trim : (amin + amax) / 2;
    snprintf(name, sizeof(name), "RC%d_TRIM", ch);
    if (!fc_mavlink_.setParam(name, static_cast<float>(t), 9, error)) return false;
    delay(30);
    ++applied;
  }
  if (applied == 0) {
    error = "no_channels_applied";
    return false;
  }
  logger_.info("ardu", "radio_calibration_applied");
  return true;
}

bool App::arduSetServoPwm(const uint8_t servo, const uint16_t pwm, const char* confirm,
                          String& error) {
  if (!confirm || strcmp(confirm, "SERVO_OUTPUT_MOVE") != 0) {
    error = "confirm_required_SERVO_OUTPUT_MOVE";
    return false;
  }
  if (servo < 1 || servo > 16) {
    error = "bad_servo";
    return false;
  }
  if (pwm < 900 || pwm > 2100) {
    error = "bad_pwm";
    return false;
  }
  if (!fc_mavlink_.sendDoSetServo(servo, pwm)) {
    error = "servo_set_failed";
    return false;
  }
  return true;
}

void App::getNavStatusJson(JsonDocument& doc) const { navbus_.toJson(doc); }

void App::getBenchStatusJson(JsonDocument& doc) const { bench_.toJson(doc); }

void App::getControlInventoryJson(JsonDocument& doc) const {
  doc.clear();
  fillControlBlockInventoryPayload(doc.to<JsonObject>(),
                                   isIdentityAssigned() ? vehicle_id_.c_str() : "",
                                   identity_record_.hardware_uid, fc_mavlink_);
}

void App::getControlStatusJson(JsonDocument& doc) const {
  doc.clear();
  fillControlStatusSnapshotPayload(doc.to<JsonObject>(),
                                   isIdentityAssigned() ? vehicle_id_.c_str() : "",
                                   identity_record_.hardware_uid, fc_mavlink_, bench_, protocol_,
                                   tx_lost_failsafe_, true, last_control_ms_, millis());
}

void App::resetNavStats() { navbus_.resetStats(); }

bool App::benchRudderTest(const uint8_t servo, const uint16_t pwm, const uint32_t duration_ms,
                          const char* confirm, String& error) {
  return bench_.rudderTest(servo, pwm, duration_ms, confirm, error);
}

bool App::benchMotorTest(const uint8_t motor, const uint8_t throttle_percent,
                         const uint32_t duration_ms, const char* confirm, String& error) {
  return bench_.motorTest(motor, throttle_percent, duration_ms, confirm, error);
}

bool App::benchKill(String& error) { return bench_.kill(error); }

void App::resetFcStats() { fc_mavlink_.resetStats(); }

void App::getGpsStatusJson(JsonDocument& doc) const {
  doc.clear();
  JsonObject gps = doc.to<JsonObject>();
  fillGpsPassportJson(gps, gps_uart_.status());
}

void App::printPicoStatus() const {
  const unsigned long now = millis();
  const Pico2SensorNodeStatus& node = pico2_sensor_.status();
  Serial.printf("pico2_seen=%s last_seen_age_ms=%lu node_id=%s\n",
                pico2_sensor_.isSeen(now) ? "true" : "false", pico2_sensor_.lastSeenAgeMs(now),
                node.node_id[0] ? node.node_id : "-");
  const CmdMagnetometerStatus& m = node.magnetometer;
  Serial.printf("mag present=%s ok=%s status=%s x=%.2f y=%.2f z=%.2f mag=%.2f err=%lu\n",
                  m.present ? "true" : "false", m.ok ? "true" : "false", m.status, m.x_uT, m.y_uT,
                  m.z_uT, m.magnitude_uT, static_cast<unsigned long>(m.read_errors));
}

void App::printAggregateSensorStatus() const {
  printPicoStatus();
  const GpsUartStatus& gps = gps_uart_.status();
  Serial.printf("gps ok=%s has_fix=%s sats=%u rx_bytes=%lu\n", gps.gps_ok ? "true" : "false",
                  gps.has_fix ? "true" : "false", gps.sats,
                  static_cast<unsigned long>(gps.rx_bytes));
}

void App::getDiagJson(JsonDocument& doc) const {
  doc["firmware_version"] = kFirmwareVersion;
  doc["board"] = "heltec_wifi_lora_32_v3";
  doc["role"] = kRole;
  doc["free_heap"] = ESP.getFreeHeap();
  doc["lora_ok"] = lora_.isReady();
  doc["duplicate_count"] = dedupe_.duplicate_count;
  doc["range_rx_count"] = range_rx_count_;
  doc["cmd_manual_control_rx_count"] = manual_control_count_;
  doc["cmd_stop_rx_count"] = cmd_stop_rx_count_;
  doc["tx_lost_failsafe"] = tx_lost_failsafe_;
  JsonDocument protoDoc;
  protocol_.toJson(protoDoc);
  doc["protocol"].set(protoDoc);
}

void App::getIdentityJson(JsonDocument& doc) const {
  doc["vehicle_id"] = isIdentityAssigned() ? vehicle_id_ : "";
  doc["node_id"] = node_id_;
  doc["identity_state"] = vehicleIdentityStateToString(identity_record_.identity_state);
  doc["hardware_uid"] = identity_record_.hardware_uid;
  doc["display_name"] = identity_record_.display_name;
  doc["vehicle_type"] = identity_record_.vehicle_type;
  doc["passport_schema_version"] = identity_record_.passport_schema_version;
  doc["assigned_by"] = identity_record_.assigned_by;
  doc["assigned_at_ms"] = identity_record_.assigned_at_ms;
  doc["first_seen_ms"] = identity_record_.first_seen_ms;
  doc["assignment_mid"] = identity_record_.assignment_mid;
  doc["last_error"] = identity_record_.last_error;
  doc["persisted"] = identity_loaded_;
}

void App::loadVehicleIdentity() {
  identity_record_ = CmdIdentityRecord{};
  CmdIdentityRecord loaded{};
  const bool have_stored = identity_storage_.load(loaded) && identity_storage_.isValid(loaded);

  if (have_stored) {
    identity_record_ = loaded;
  } else {
    vehicleIdentityMakeHardwareUid(identity_record_.hardware_uid,
                                   sizeof(identity_record_.hardware_uid));
    identity_record_.version = CmdIdentityRecord::kVersion;
    identity_record_.passport_schema_version = CmdIdentityRecord::kSchemaVersion;
    identity_record_.identity_state = VehicleIdentityState::kUnassigned;
    identity_record_.first_seen_ms = millis();
    strlcpy(identity_record_.vehicle_type, "boat", sizeof(identity_record_.vehicle_type));
#if ARGO_IDENTITY_LEGACY_SEED
    if (kDefaultVehicleId[0] && strcasecmp(kDefaultVehicleId, "UNKNOWN") != 0 &&
        strcasecmp(kDefaultVehicleId, "UNASSIGNED") != 0) {
      String reason;
      if (vehicleIdentityValidateVehicleId(kDefaultVehicleId, &reason)) {
        identity_record_.identity_state = VehicleIdentityState::kAssigned;
        strlcpy(identity_record_.vehicle_id, kDefaultVehicleId,
                sizeof(identity_record_.vehicle_id));
        vehicleIdentityVehicleIdToNodeId(kDefaultVehicleId, identity_record_.node_id,
                                         sizeof(identity_record_.node_id));
        if (kDefaultNodeId[0]) {
          strlcpy(identity_record_.node_id, kDefaultNodeId, sizeof(identity_record_.node_id));
        }
        strlcpy(identity_record_.assigned_by, "LEGACY_BUILD",
                sizeof(identity_record_.assigned_by));
        identity_record_.assigned_at_ms = millis();
      }
    }
#endif
    identity_storage_.save(identity_record_);
  }

  vehicle_id_ = identity_record_.vehicle_id;
  node_id_ = identity_record_.node_id;
  if (identity_record_.display_name[0]) vehicle_name_ = identity_record_.display_name;
  identity_loaded_ = true;
  logger_.info("identity", vehicleIdentityStateToString(identity_record_.identity_state));
}

bool App::saveVehicleIdentity(const char* last_error) {
  identity_record_.version = CmdIdentityRecord::kVersion;
  strlcpy(identity_record_.vehicle_id, vehicle_id_.c_str(), sizeof(identity_record_.vehicle_id));
  strlcpy(identity_record_.node_id, node_id_.c_str(), sizeof(identity_record_.node_id));
  strlcpy(identity_record_.display_name, vehicle_name_.c_str(),
          sizeof(identity_record_.display_name));
  if (last_error) {
    strlcpy(identity_record_.last_error, last_error, sizeof(identity_record_.last_error));
  }
  if (!identity_storage_.save(identity_record_)) {
    strlcpy(identity_record_.last_error, "storage_error", sizeof(identity_record_.last_error));
    return false;
  }
  identity_loaded_ = true;
  return true;
}

bool App::isIdentityAssigned() const {
  return identity_record_.identity_state == VehicleIdentityState::kAssigned &&
         vehicle_id_.length() > 0;
}

const char* App::effectiveSrcId() const {
  return isIdentityAssigned() ? vehicle_id_.c_str() : "unknown";
}

bool App::messageTargetsThisDevice(JsonDocument& doc) const {
  const char* to = doc["to"] | "";
  const char* hid = docHardwareUid(doc);
  if (hid[0] && strcasecmp(hid, identity_record_.hardware_uid) == 0) return true;
  if (!to[0] || strcasecmp(to, "unknown") == 0) return true;
  if (isIdentityAssigned()) return strcasecmp(to, vehicle_id_.c_str()) == 0;
  return vehicle_id_.length() > 0 && strcasecmp(to, vehicle_id_.c_str()) == 0;
}

void App::fillPassportPayload(JsonObject p, const int rssi, const float snr) const {
  p["schema_version"] = identity_record_.passport_schema_version;
  if (isIdentityAssigned()) {
    p["vehicle_id"] = vehicle_id_;
  } else {
    p["vehicle_id"].set(nullptr);
  }
  p["identity_state"] = vehicleIdentityStateToString(identity_record_.identity_state);
  p["hardware_uid"] = identity_record_.hardware_uid;
  if (identity_record_.display_name[0]) p["display_name"] = identity_record_.display_name;
  p["vehicle_type"] = identity_record_.vehicle_type;
  p["platform"] = "surface";
  p["role"] = "single_or_swarm_member";

  JsonObject controller = p["controller"].to<JsonObject>();
  controller["type"] = "commander";
  controller["firmware_name"] = "boat-heltec-cmd";
  controller["firmware_version"] = kFirmwareVersion;
  controller["build"] = kFirmwareVersion;
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  controller["mavlink_system_id"] = fc.mav_sysid;
  controller["mavlink_component_id"] = fc.mav_compid;
  controller["flight_controller_detected"] = fc.connected;
  controller["flight_controller_type"] = fc.connected ? "ArduPilot" : "";
  controller["flight_controller_version"] = nullptr;

  JsonObject gateway = p["gateway"].to<JsonObject>();
  gateway["preferred_gateway_id"] = last_tx_id_.length() > 0 ? last_tx_id_ : "TX-001";
  gateway["preferred_link"] = "lora_heltec";
  gateway["last_link"] = "lora_heltec";
  gateway["protocol"] = "nsu_gateway_json_lines";

  JsonObject radio = p["radio"].to<JsonObject>();
  radio["rssi"] = rssi;
  radio["snr"] = snr;
  radio["last_rtt_ms"] = nullptr;

  JsonObject capabilities = p["capabilities"].to<JsonObject>();
  capabilities["telemetry"] = true;
  capabilities["diagnostic_ping"] = true;
  capabilities["passport"] = true;
  capabilities["identity_provisioning"] = true;
  capabilities["manual_control"] = false;
  capabilities["mission_execution"] = false;
  capabilities["swarm_runtime"] = false;
  capabilities["range_test"] = false;

  JsonObject safety = p["safety"].to<JsonObject>();
  safety["control_allowed"] = false;
  safety["manual_control_allowed"] = false;
  safety["mission_allowed"] = false;
  safety["swarm_execution_allowed"] = false;
  safety["bench_only"] = true;

  JsonObject power = p["power"].to<JsonObject>();
  if (fc.battery_voltage_v > 0.0f) {
    power["battery_present"] = true;
    power["battery_voltage"] = fc.battery_voltage_v;
    if (fc.battery_remaining_pct >= 0) power["battery_percent"] = fc.battery_remaining_pct;
    else power["battery_percent"] = nullptr;
  } else {
    power["battery_present"] = nullptr;
    power["battery_voltage"] = nullptr;
    power["battery_percent"] = nullptr;
  }

  JsonObject sensors = p["sensors"].to<JsonObject>();
  const GpsUartStatus& gps = gps_uart_.status();
  if (gps.enabled) {
    sensors["gps"] = gpsSensorSummaryFromStatus(gps);
  } else {
    sensors["gps"] = fc.gps_fix_type > 0 ? "present" : "unknown";
  }
  sensors["imu"] = "unknown";
  sensors["compass"] = "not_integrated";
  sensors["barometer"] = "unknown";
  if (kPico2SensorEnabled) {
    sensors["magnetometer"] = magnetometerSensorSummary(pico2_sensor_.status());
  } else {
    sensors["magnetometer"] = "unknown";
  }

  JsonObject sensor_status = p["sensor_status"].to<JsonObject>();
  if (gps.enabled) {
    JsonObject gps_obj = sensor_status["gps"].to<JsonObject>();
    fillGpsPassportJson(gps_obj, gps);
  }
  if (kPico2SensorEnabled) {
    JsonObject mag_obj = sensor_status["magnetometer"].to<JsonObject>();
    if (pico2_sensor_.isSeen(millis())) {
      fillMagnetometerPassportJson(mag_obj, pico2_sensor_.status());
    } else {
      fillMagNotSeenJson(mag_obj);
    }
  }

  JsonObject provenance = p["provenance"].to<JsonObject>();
  provenance["assigned_by"] = identity_record_.assigned_by[0] ? identity_record_.assigned_by : nullptr;
  if (identity_record_.assigned_at_ms > 0) {
    provenance["assigned_at"] = identity_record_.assigned_at_ms;
  } else {
    provenance["assigned_at"] = nullptr;
  }
  provenance["source"] = "tx_gateway_lora";
  provenance["notes"] = "";
}

void App::sendPassportSnapshot(const char* ack_mid, const int rssi, const float snr) {
  (void)rssi;
  (void)snr;
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "passport";
  doc["mid"] = String("ps-") + String(millis());
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  doc["ids"] = vehicleIdentityStateToString(identity_record_.identity_state);
  doc["sch"] = identity_record_.passport_schema_version;
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  doc["fc"] = fc.connected;
  doc["arm"] = fc.armed;
  if (fc.battery_voltage_v > 0.0f) doc["bat"] = fc.battery_voltage_v;
  doc["gps"] = fc.gps_fix_type;
  doc["sats"] = fc.gps_sats;
  if (gps_uart_.status().enabled) {
    JsonObject gu = doc["gu"].to<JsonObject>();
    fillGpsCompactJson(gu, gps_uart_.status(), true);
  }
  if (kPico2SensorEnabled) {
    JsonObject mg = doc["mg"].to<JsonObject>();
    if (pico2_sensor_.isSeen(millis())) {
      fillMagCompactJson(mg, pico2_sensor_.status());
    } else {
      mg["seen"] = false;
      mg["ok"] = false;
      mg["st"] = "pico2_not_seen";
    }
  }
  if (sendJsonLine(doc, "passport", false)) {
    logger_.info("passport", "passport_snapshot");
  } else {
    logger_.warn("passport", "passport_oversize");
  }
}

void App::sendDeviceIdentityUnknown() {
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "id_unk";
  doc["mid"] = String("uk-") + String(millis());
  doc["hid"] = identity_record_.hardware_uid;
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  doc["fc"] = fc.connected;
  sendJsonLine(doc, "id_unk", false);
  last_identity_unknown_ms_ = millis();
  logger_.info("identity", "device_identity_unknown");
}

void App::sendVehicleIdentityAck(const char* ack_mid, const bool ok, const char* reason) {
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "id_ack";
  doc["mid"] = String("ia-") + String(millis());
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  doc["ok"] = ok;
  if (!ok && reason && reason[0]) doc["rsn"] = reason;
  doc["ids"] = vehicleIdentityStateToString(identity_record_.identity_state);
  doc["per"] = ok && identity_loaded_;
  sendJsonLine(doc, "id_ack", false);
}

void App::sendVehicleStatus(const char* ack_mid, const int rssi, const float snr) {
  (void)rssi;
  (void)snr;
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "v_st";
  doc["mid"] = String("vs-") + String(millis());
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  doc["ids"] = vehicleIdentityStateToString(identity_record_.identity_state);
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  doc["fc"] = fc.connected;
  if (gps_uart_.status().enabled) {
    JsonObject gu = doc["gu"].to<JsonObject>();
    fillGpsCompactJson(gu, gps_uart_.status(), true);
  }
  if (kPico2SensorEnabled) {
    JsonObject mg = doc["mg"].to<JsonObject>();
    if (pico2_sensor_.isSeen(millis())) {
      fillMagCompactJson(mg, pico2_sensor_.status());
    } else {
      mg["seen"] = false;
      mg["ok"] = false;
      mg["st"] = "pico2_not_seen";
    }
  }
  sendJsonLine(doc, "v_st", false);
}

void App::sendControlBlockInventory(const char* ack_mid) {
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "cbi";
  doc["mid"] = String("cbi-") + String(millis());
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  fillControlBlockInventoryCompact(doc["p"].to<JsonObject>(),
                                   isIdentityAssigned() ? vehicle_id_.c_str() : "",
                                   identity_record_.hardware_uid, fc_mavlink_);
  if (sendJsonLine(doc, "cbi", false)) {
    logger_.info("control", "control_block_inventory");
  } else {
    logger_.warn("control", "control_block_inventory_oversize");
  }
}

void App::sendControlStatusSnapshot(const char* ack_mid) {
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "cst";
  doc["mid"] = String("cst-") + String(millis());
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  fillControlStatusSnapshotPayload(doc["p"].to<JsonObject>(),
                                   isIdentityAssigned() ? vehicle_id_.c_str() : "",
                                   identity_record_.hardware_uid, fc_mavlink_, bench_, protocol_,
                                   tx_lost_failsafe_, true, last_control_ms_, millis());
  if (sendJsonLine(doc, "cst", false)) {
    logger_.info("control", "control_status_snapshot");
  } else {
    logger_.warn("control", "control_status_snapshot_oversize");
  }
}

void App::handleRequestPassport(JsonDocument& doc, const int rssi, const float snr) {
  if (!messageTargetsThisDevice(doc)) return;
  sendPassportSnapshot(nsuAckMid(doc), rssi, snr);
}

void App::handleProvisionVehicleIdentity(JsonDocument& doc) {
  if (!messageTargetsThisDevice(doc)) return;
  const char* mid = nsuAckMid(doc);
  JsonObjectConst p = doc["p"].as<JsonObjectConst>();

  if (!p.isNull() && !vehicleIdentityProvisionPayloadSafe(p)) {
    sendVehicleIdentityAck(mid, false, "unsafe_payload");
    return;
  }

  const char* hid = docHardwareUid(doc);
  if (!hid[0] || strcasecmp(hid, identity_record_.hardware_uid) != 0) {
    sendVehicleIdentityAck(mid, false, "hardware_uid_mismatch");
    return;
  }

  const char* new_vid = doc["vid"] | p["vehicle_id"] | "";
  String vid_reason;
  if (!vehicleIdentityValidateVehicleId(new_vid, &vid_reason)) {
    sendVehicleIdentityAck(mid, false, "vehicle_id_invalid");
    return;
  }

  const bool override_allowed = (doc["ovr"] | 0) != 0 || (p["operator_override"] | false);
  if (isIdentityAssigned() && !override_allowed) {
    sendVehicleIdentityAck(mid, false, "already_assigned");
    return;
  }

  if (identity_record_.identity_state == VehicleIdentityState::kLocked) {
    sendVehicleIdentityAck(mid, false, "provisioning_disabled");
    return;
  }

  vehicle_id_ = new_vid;
  vehicleIdentityVehicleIdToNodeId(new_vid, identity_record_.node_id,
                                   sizeof(identity_record_.node_id));
  node_id_ = identity_record_.node_id;
  const char* dname = doc["dn"] | p["display_name"] | "";
  if (dname[0]) {
    strlcpy(identity_record_.display_name, dname, sizeof(identity_record_.display_name));
    vehicle_name_ = dname;
  }
  const char* vtype = p["vehicle_type"] | "";
  if (vtype[0]) strlcpy(identity_record_.vehicle_type, vtype, sizeof(identity_record_.vehicle_type));
  const char* assigned_by = p["assigned_by"] | "ARGO_NSU";
  strlcpy(identity_record_.assigned_by, assigned_by, sizeof(identity_record_.assigned_by));
  if (mid && mid[0]) strlcpy(identity_record_.assignment_mid, mid, sizeof(identity_record_.assignment_mid));
  identity_record_.identity_state = VehicleIdentityState::kAssigned;
  identity_record_.assigned_at_ms = millis();

  if (!saveVehicleIdentity("")) {
    sendVehicleIdentityAck(mid, false, "storage_error");
    return;
  }

  sendVehicleIdentityAck(mid, true, nullptr);
  logger_.info("identity", ("assigned " + vehicle_id_).c_str());
  sendPassportSnapshot(mid);
}

void App::maybeSendIdentityUnknown() {
  if (isIdentityAssigned() || !isTransmitterConnected()) return;
  const unsigned long now = millis();
  if (last_identity_unknown_ms_ > 0 && (now - last_identity_unknown_ms_) < kIdentityUnknownIntervalMs) {
    return;
  }
  sendDeviceIdentityUnknown();
}

void App::loadPersistentBind() {
  cmd_bind_record_ = CmdPersistentBindRecord{};
  if (!cmd_bind_storage_.load(cmd_bind_record_)) {
    cmd_bound_ = false;
    persisted_bind_ = false;
    bind_last_error_ = "bind_record_invalid";
    logger_.warn("bind", "invalid_or_missing_record");
    return;
  }
  if (!cmd_bind_record_.bound) {
    cmd_bound_ = false;
    persisted_bind_ = false;
    return;
  }
  if (!persistentBindTokenValid(cmd_bind_record_.bind_token)) {
    cmd_bound_ = false;
    persisted_bind_ = false;
    bind_last_error_ = "token_missing";
    cmd_bind_storage_.clear();
    return;
  }
  cmd_bound_ = true;
  persisted_bind_ = true;
  bound_tx_id_ = cmd_bind_record_.bound_tx_id;
  bind_token_ = cmd_bind_record_.bind_token;
  bind_token_ref_ = cmd_bind_record_.token_ref;
  bind_epoch_ = cmd_bind_record_.bind_epoch;
  bound_since_ms_ = cmd_bind_record_.bound_since_ms;
  logger_.info("bind", "persisted_bind_loaded");
}

bool App::savePersistentBind(const char* last_error) {
  cmd_bind_record_.version = CmdPersistentBindRecord::kVersion;
  cmd_bind_record_.bound = cmd_bound_ && bind_token_.length() > 0;
  strlcpy(cmd_bind_record_.own_vehicle_id, vehicle_id_.c_str(),
          sizeof(cmd_bind_record_.own_vehicle_id));
  strlcpy(cmd_bind_record_.own_node_id, node_id_.c_str(), sizeof(cmd_bind_record_.own_node_id));
  strlcpy(cmd_bind_record_.bound_tx_id, bound_tx_id_.c_str(), sizeof(cmd_bind_record_.bound_tx_id));
  strlcpy(cmd_bind_record_.bind_token, bind_token_.c_str(), sizeof(cmd_bind_record_.bind_token));
  persistentBindMakeTokenRef(cmd_bind_record_.bind_token, cmd_bind_record_.token_ref,
                             sizeof(cmd_bind_record_.token_ref));
  bind_token_ref_ = cmd_bind_record_.token_ref;
  cmd_bind_record_.bind_epoch = bind_epoch_;
  if (cmd_bind_record_.bound_since_ms == 0) cmd_bind_record_.bound_since_ms = millis();
  bound_since_ms_ = cmd_bind_record_.bound_since_ms;
  if (last_error) strlcpy(cmd_bind_record_.last_error, last_error, sizeof(cmd_bind_record_.last_error));
  if (!cmd_bind_storage_.save(cmd_bind_record_)) {
    bind_last_error_ = "bind_save_failed";
    return false;
  }
  persisted_bind_ = cmd_bind_record_.bound;
  return true;
}

void App::sendBindAck(const char* ack_mid, const bool ok, const char* reason, const char* token) {
  JsonDocument ack;
  ack["v"] = 1;
  ack["t"] = "bind_ack";
  ack["mid"] = String("boat-bind-ack-") + String(millis());
  if (ack_mid) ack["ack"] = ack_mid;
  ack["ok"] = ok;
  ack["reason"] = reason ? reason : "";
  ack["vid"] = vehicle_id_;
  ack["nid"] = node_id_;
  ack["epoch"] = bind_epoch_;
  if (ok && token && token[0]) ack["token"] = token;
  sendJsonLine(ack, "bind_ack", false);
}

void App::sendUnbindAck(const char* ack_mid, const bool ok, const char* reason) {
  JsonDocument ack;
  ack["v"] = 1;
  ack["t"] = "unbind_ack";
  ack["mid"] = String("boat-unbind-ack-") + String(millis());
  if (ack_mid) ack["ack"] = ack_mid;
  ack["ok"] = ok;
  ack["reason"] = reason ? reason : "";
  ack["vid"] = vehicle_id_;
  sendJsonLine(ack, "unbind_ack", false);
}

bool App::validateUnbindToken(const char* tref) const {
  if (!tref || !tref[0]) return false;
  if (bind_token_ref_.length() > 0) return bind_token_ref_ == tref;
  return strncmp(bind_token_.c_str(), tref, strlen(tref)) == 0;
}

void App::handleBindRequest(JsonDocument& doc) {
  const char* mid = protocolGetMid(doc);
  const String tx_id = doc["tx"] | "";
  const String vid = doc["vid"] | "";
  if (vid.length() > 0 && vid != vehicle_id_) {
    sendBindAck(mid, false, "vehicle_mismatch");
    return;
  }
  if (cmd_bound_ && bound_tx_id_.length() > 0 && bound_tx_id_ != tx_id) {
    sendBindAck(mid, false, "already_bound");
    return;
  }
  if (cmd_bound_ && bound_tx_id_ == tx_id) {
    sendBindAck(mid, true, "already_bound_same_tx", bind_token_.c_str());
    return;
  }
  char token[33];
  persistentBindMakeToken(token, sizeof(token));
  bound_tx_id_ = tx_id.length() > 0 ? tx_id : "TX";
  bind_token_ = token;
  persistentBindMakeTokenRef(bind_token_.c_str(), cmd_bind_record_.token_ref,
                             sizeof(cmd_bind_record_.token_ref));
  bind_token_ref_ = cmd_bind_record_.token_ref;
  bind_epoch_ = doc["epoch"] | millis();
  cmd_bound_ = true;
  persisted_bind_ = true;
  bound_since_ms_ = millis();
  savePersistentBind("");
  sendBindAck(mid, true, "bound", bind_token_.c_str());
  logger_.info("bind", "bind_accepted");
}

void App::handleUnbindRequest(JsonDocument& doc) {
  const char* mid = protocolGetMid(doc);
  const String tx_id = doc["tx"] | "";
  const char* tref = doc["tref"] | "";
  if (cmd_bound_ && bound_tx_id_.length() > 0 && tx_id.length() > 0 && bound_tx_id_ != tx_id) {
    sendUnbindAck(mid, false, "bound_to_other_tx");
    return;
  }
  if (cmd_bound_ && !validateUnbindToken(tref)) {
    sendUnbindAck(mid, false, "token_invalid");
    return;
  }
  cmd_bound_ = false;
  persisted_bind_ = false;
  bound_tx_id_ = "";
  bind_token_ = "";
  bind_token_ref_ = "";
  bind_epoch_ = 0;
  cmd_bind_storage_.clear();
  sendUnbindAck(mid, true, "unbound");
  logger_.info("bind", "unbound");
}

void App::unbindLocal() {
  cmd_bound_ = false;
  persisted_bind_ = false;
  bound_tx_id_ = "";
  bind_token_ = "";
  bind_token_ref_ = "";
  bind_epoch_ = 0;
  cmd_bind_storage_.clear();
  logger_.warn("bind", "cmd_local_unbind");
}

void App::getBindJson(JsonDocument& doc) const {
  doc["bound"] = cmd_bound_;
  doc["persisted"] = persisted_bind_;
  doc["state"] = cmd_bound_ ? "BOUND" : "FREE";
  doc["bind_state"] = cmd_bound_ ? "BOUND" : "FREE";
  doc["own_vehicle_id"] = vehicle_id_;
  doc["own_node_id"] = node_id_;
  doc["bound_tx_id"] = bound_tx_id_;
  doc["bind_epoch"] = bind_epoch_;
  doc["token_status"] = bind_token_.length() > 0 ? "stored" : "missing";
  doc["token_ref"] = bind_token_ref_;
  doc["bound_since_ms"] = bound_since_ms_;
  doc["last_tx_seen_ms"] = last_tx_rx_ms_;
  doc["last_error"] = bind_last_error_;
  doc["transmitter_connected"] = isTransmitterConnected();
}
