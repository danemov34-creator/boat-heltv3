#include "app.h"

#include <Preferences.h>
#include <WiFi.h>
#include <cstring>

#include "ardu_param_safety.h"
#include "control_inventory.h"
#include "hardware_config.h"
#include "m19_binary_ping.h"
#include "m19_loopback.h"
#include "pico2_sensor_config.h"
#include "pico2_sensor_types.h"
#include "protocol_constants.h"
#include "protocol_types.h"
#include "tlm_ratio.h"
#include "vehicle_identity.h"
#include "passport_config.h"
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
  loadPassportConfig();
  loadTlmRatio();
  loadPersistentBind();
  fc_mavlink_.begin(&logger_);
  gps_uart_.begin(&logger_);
  pico2_sensor_.begin(&logger_);
  navbus_.begin(&logger_);
  vesc_.begin(&logger_);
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
  processPendingLoopbackEcho();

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
    // Heartbeat is the link clock and must not be muted by M19 snapshot/soak
    // policy. sendJsonLine() still applies CAD/soft-LBT and can safely defer a
    // busy channel without enabling physical output.
    last_hb = now;
    sendVehicleHeartbeat();
  }

  protocol_.setConnected(isTransmitterConnected());
  protocol_.updateLinkHealth(now);
  // Count expected TX heartbeats that did not arrive (for offline N>=3 gate).
  const unsigned long expected_tx_hb_ms =
      kM19LoopbackEnabled ? kM19TxDiagnosticKeepaliveMs : kTxHeartbeatIntervalMs;
  if (last_tx_rx_ms_ > 0 && last_expected_tx_hb_ms_ > 0 &&
      (now - last_expected_tx_hb_ms_) >= expected_tx_hb_ms) {
    last_expected_tx_hb_ms_ = now;
    if ((now - last_tx_rx_ms_) > kLinkOnlineTtlMs && tx_missed_heartbeats_ < 255) {
      ++tx_missed_heartbeats_;
    }
  }
  updateLinkHistorySample();
  fc_mavlink_.update(now);
  gps_uart_.update(now);
  pico2_sensor_.update(now);
  navbus_.update(now);
  vesc_.update(now);
  bench_.update(now);
  usb_monitor_.poll(*this);
  maybeSendIdentityUnknown();
  maybeAutoSendPassport();
  maybeSendRuntimeSnapshots();
  maybeLogHardwareDetect();
  updateIndicators();
  updateDisplay();

  if (ap_active_) {
    g_web.loop();
    if (ap_auto_stop_timeout_ms_ > 0 && getAccessPointAutoStopRemainingMs() == 0) stopAccessPoint();
  }
}

LinkPresenceState App::transmitterLinkState() const {
  return computeLinkPresence(last_tx_rx_ms_, millis(), tx_missed_heartbeats_);
}

bool App::isTransmitterConnected() const {
  // ONLINE or STALE — do not flap failsafe/UI on a single missed heartbeat.
  return linkPresenceIsConnected(transmitterLinkState());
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
  (void)requires_ack;
  String line;
  if (serializeJson(doc, line) == 0) {
    logger_.warn("snap", "SNAP_ENCODE_ERROR");
    return false;
  }
  if (line.length() > kMaxLoraPacketBytes) {
    protocol_.onDroppedOversizedTx(type_hint, line.length());
    char drop_msg[48];
    snprintf(drop_msg, sizeof(drop_msg), "SNAP_DROP_SIZE %s %u",
             type_hint ? type_hint : "?", static_cast<unsigned>(line.length()));
    logger_.warn("snap", drop_msg);
    return false;
  }
  const bool is_echo =
      type_hint && (strcmp(type_hint, kLoraLoopbackPong) == 0 ||
                    strcmp(type_hint, kLoraLoopbackIntentAck) == 0 ||
                    strcmp(type_hint, kLoraLoopbackNeutralAck) == 0);
  if (!m19TryListenBeforeTalk(is_echo)) {
    logger_.info("lora", "lbt_defer");
    return false;
  }
  if (!lora_.sendLine(line, type_hint)) {
    logger_.warn("lora", "LORA_SEND_FAIL");
    return false;
  }
  protocol_.onTx(type_hint, line.length());
  logger_.info("lora", "LORA_SEND_OK");
  char age_msg[40];
  snprintf(age_msg, sizeof(age_msg), "LAST_LORA_TX_MS %lu", static_cast<unsigned long>(millis()));
  logger_.info("lora", age_msg);
  logger_.info("lora_tx", type_hint ? type_hint : "msg");
  return true;
}

bool App::m19TryListenBeforeTalk(const bool is_echo) {
  if (!kM19LoopbackEnabled || !kM19ListenBeforeTalk) return true;
  const unsigned long now = millis();
  if (lbt_backoff_until_ms_ > now) {
    ++soft_lbt_defer_count_;
    return false;
  }
  const unsigned long last_rx = lora_.lastRxMs();
  if (!is_echo && last_rx > 0 && (now - last_rx) < kM19SoftLbtRecentRxMs) {
    ++soft_lbt_defer_count_;
    soft_lbt_active_ = true;
    lbt_backoff_until_ms_ =
        now + kM19BusyBackoffMinMs + static_cast<unsigned long>(random(kM19BusyBackoffMaxMs - kM19BusyBackoffMinMs + 1));
    return false;
  }
  cad_hardware_active_ = lora_.cadHardwareAvailable();
  if (!kM19CadEnabled || !cad_hardware_active_) {
    soft_lbt_active_ = true;
    return true;
  }
  const auto cad = lora_.scanChannelActivity();
  if (cad == LoraJsonLink::CadResult::Free) {
    soft_lbt_active_ = false;
    return true;
  }
  if (cad == LoraJsonLink::CadResult::Busy) {
    soft_lbt_active_ = false;
    lbt_backoff_until_ms_ =
        now + kM19BusyBackoffMinMs + static_cast<unsigned long>(random(kM19BusyBackoffMaxMs - kM19BusyBackoffMinMs + 1));
    ++soft_lbt_defer_count_;
    return false;
  }
  soft_lbt_active_ = true;
  cad_hardware_active_ = false;
  return true;
}

void App::m19SetQuietMode(const bool active, const uint8_t level) {
  const uint8_t next_level = active ? level : kM19QuietOff;
  if (active == quiet_mode_active_ && next_level == quiet_mode_level_) return;
  quiet_mode_active_ = active;
  quiet_mode_level_ = next_level;
  if (active) {
    ++quiet_mode_enter_count_;
    logger_.info("m19", quiet_mode_level_ == kM19QuietLight ? "quiet_mode_enter_light" : "quiet_mode_enter");
  } else {
    ++quiet_mode_exit_count_;
    logger_.info("m19", "quiet_mode_exit");
  }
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
  // M19.CMD_TX_NAV_UI_STABILIZATION.1: 1 Hz read-only heartbeat under 220 B.
  // Full coordinates/IMU remain in low-rate nav_snap; n is a compact health hint.
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "veh_hb";
  doc["seq"] = ++cmd_seq_;
  doc["up"] = millis();
  if (isIdentityAssigned() && vehicle_id_.length() > 0) doc["vid"] = vehicle_id_;
  if (node_id_.length() > 0) doc["cid"] = node_id_;
  if (!isIdentityAssigned()) doc["hid"] = identity_record_.hardware_uid;
  doc["fc"] = fc_mavlink_.status().connected;
  doc["po"] = false;
  const NavStatus& nav = navbus_.status();
  navbus_.fillHeartbeatCompact(doc["n"].to<JsonObject>());
  doc["flt"] = (nav.parse_errors > 0 || nav.oversized_lines > 0) ? 1 : 0;
  if (!sendJsonLine(doc, "veh_hb", false)) {
    logger_.warn("lora", "packet_too_large_or_radio_busy");
  }
}

void App::sendPong(const char* reply_to, const char* nsu_mid, const int rssi, const float snr) {
  JsonDocument pong;
  pong["v"] = 1;
  pong["t"] = "pong";
  pong["mid"] = String("pg") + String(millis() % 1000000);
  if (reply_to && reply_to[0]) pong["reply_to"] = reply_to;
  if (isIdentityAssigned() && vehicle_id_.length() > 0) pong["vid"] = vehicle_id_;
  pong["ok"] = 1;
  if (nsu_mid && nsu_mid[0]) pong["nsu_mid"] = nsu_mid;
  pong["hid"] = identity_record_.hardware_uid;
  if (rssi != 0) pong["rssi"] = rssi;
  if (snr != 0.0f) pong["snr"] = snr;
  if (sendJsonLine(pong, "pong", false)) {
    protocol_.onPongSent();
    ++pong_sent_count_;
  } else {
    ++radio_tx_fail_count_;
  }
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
  const bool is_loopback =
      kM19LoopbackEnabled && type &&
      (strcmp(type, kLoraLoopbackPing) == 0 || strcmp(type, kNsuControlLoopbackPing) == 0 ||
       strcmp(type, kLoraLoopbackIntent) == 0 || strcmp(type, kNsuControlLoopbackIntentEcho) == 0 ||
       strcmp(type, kLoraLoopbackNeutral) == 0 || strcmp(type, kNsuControlNeutralEcho) == 0);
  if (mid && mid[0] && !is_ping && !is_loopback && dedupe_.isDuplicate(mid)) {
    logger_.info("lora", "duplicate_message");
    if (protocolTypeIs(doc, "stop", "stop_control")) sendAck(mid, true);
    return;
  }
  if (mid && mid[0] && !is_ping && !is_loopback) dedupe_.remember(mid);
  handleIncomingJson(doc, rssi, snr);
}

void App::handleIncomingJson(JsonDocument& doc, const int rssi, const float snr) {
  const char* type = protocolGetType(doc);
  protocol_.onRx(type, strlen(type), rssi, snr);
  logger_.info("lora_rx", type);
  // M19 reverse-path debug: always print RX type on USB serial for bench.
  if (kM19LoopbackEnabled && type && type[0]) {
    Serial.printf("[m19_rx] t=%s to=%s from=%s rssi=%d\n", type, doc["to"] | "",
                  doc["from"] | "", rssi);
  }
  // Any valid LoRa packet from TX refreshes link presence (not only tx_hb).
  last_tx_rx_ms_ = millis();
  tx_missed_heartbeats_ = 0;
  {
    char age_msg[40];
    snprintf(age_msg, sizeof(age_msg), "LAST_LORA_RX_MS %lu", static_cast<unsigned long>(millis()));
    logger_.info("lora", age_msg);
  }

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
    tx_missed_heartbeats_ = 0;
    last_expected_tx_hb_ms_ = millis();
    last_tx_id_ = doc["tx"] | "TX";
    protocol_.updateSeq(protocolGetSeq(doc));
    return;
  }

  if (protocolTypeIs(doc, "ping", nullptr)) {
    ++ping_rx_count_;
    if (!messageTargetsThisDevice(doc) && !kM19LoopbackEnabled) return;
    protocol_.onPingReceived();
    sendPong(protocolGetMid(doc), doc["nsu_mid"] | "", rssi, snr);
    return;
  }

  // M19.0 SAFE loopback — echo only; NEVER applyLoraMcToFc_ / motor / servo / PWM.
  if (kM19LoopbackEnabled) {
    if (protocolTypeIs(doc, kLoraSoakBegin, kNsuControlLoopbackSoakBegin)) {
      uint8_t qlevel = kM19QuietMinimal;
      const int qm = doc["qm"] | -1;
      if (qm == static_cast<int>(kM19QuietLight)) qlevel = kM19QuietLight;
      else if (qm == static_cast<int>(kM19QuietMinimal)) qlevel = kM19QuietMinimal;
      else if (qm == static_cast<int>(kM19QuietOff)) qlevel = kM19QuietOff;
      else if (qm == static_cast<int>(kM19QuietFull)) qlevel = kM19QuietFull;
      const char* qms = doc["quiet_mode"] | "";
      if (strcasecmp(qms, "light") == 0) qlevel = kM19QuietLight;
      else if (strcasecmp(qms, "minimal") == 0) qlevel = kM19QuietMinimal;
      else if (strcasecmp(qms, "off") == 0) qlevel = kM19QuietOff;
      const bool bin_req = doc["bin"] | doc["binary_air"] | false;
      m19SetBinaryAirRuntime(bin_req);
      const char* rfp = doc["rfp"] | doc["rf_profile"] | "";
      if (rfp[0]) {
        float bw = 125.0f;
        uint16_t pre = 8;
        if (strcasecmp(rfp, kM19RfProfileFast) == 0 || strcasecmp(rfp, kM19RfProfileFastBw250) == 0 ||
            strcasecmp(rfp, kM19RfProfilePingReady) == 0) {
          bw = 250.0f;
          pre = 6;
        }
        lora_.applyModemParams(bw, 7, 5, pre);
        rf_profile_id_ = rfp;
      }
      m19SetQuietMode(true, qlevel);
      return;
    }
    if (protocolTypeIs(doc, kLoraSoakEnd, kNsuControlLoopbackSoakEnd)) {
      m19SetQuietMode(false, kM19QuietOff);
      m19SetBinaryAirRuntime(false);
      return;
    }
    if (protocolTypeIs(doc, kLoraRadioProfileQuery, nullptr)) {
      JsonDocument reply;
      reply["v"] = 1;
      reply["t"] = kLoraRadioProfileReply;
      reply["mid"] = String("rfpr") + String(millis() % 1000000);
      reply["ok"] = 1;
      reply["bw"] = lora_.bandwidthKhz();
      reply["sf"] = lora_.spreadingFactor();
      reply["cr"] = lora_.codingRate();
      reply["pre"] = lora_.preambleLen();
      reply["rfp"] = rf_profile_id_;
      reply["bin"] = m19BinaryAirActive() ? 1 : 0;
      reply["ver"] = static_cast<int>(kM19BinaryPingVersion);
      JsonObject p = reply["p"].to<JsonObject>();
      p["profile_id"] = rf_profile_id_;
      p["bandwidth"] = lora_.bandwidthKhz();
      p["bandwidth_hz"] = static_cast<long>(lora_.bandwidthKhz() * 1000.0f);
      p["spreading_factor"] = lora_.spreadingFactor();
      p["coding_rate"] = lora_.codingRate();
      p["binary_air"] = m19BinaryAirActive();
      p["active_air_format"] = m19BinaryAirActive() ? "binary_12b" : "ultra_compact";
      p["supports_binary_ping_air"] = true;
      p["binary_ping_version"] = static_cast<int>(kM19BinaryPingVersion);
      p["max_payload_bytes"] = static_cast<int>(kM19PingBinaryBytes);
      p["firmware_role"] = "commander";
      p["physical_output"] = false;
      sendJsonLine(reply, kLoraRadioProfileReply, false);
      return;
    }
    if (protocolTypeIs(doc, kLoraLoopbackPing, kNsuControlLoopbackPing)) {
      handleLoopbackPing(doc, rssi, snr);
      return;
    }
    if (protocolTypeIs(doc, kLoraLoopbackIntent, kNsuControlLoopbackIntentEcho)) {
      handleLoopbackIntentEcho(doc, rssi, snr);
      return;
    }
    if (protocolTypeIs(doc, kLoraLoopbackNeutral, kNsuControlNeutralEcho)) {
      handleLoopbackNeutralEcho(doc, rssi, snr);
      return;
    }
    // M19.1 limited physical bench — typed only; throttle forced 0; steering clamped.
    if (protocolTypeIs(doc, kNsuBenchOutputEnable, nullptr) ||
        protocolTypeIs(doc, kNsuBenchOutputDisable, nullptr) ||
        protocolTypeIs(doc, kNsuBenchNeutral, nullptr) ||
        protocolTypeIs(doc, kNsuBenchSteeringTest, nullptr) ||
        protocolTypeIs(doc, kNsuBenchOutputStatus, nullptr)) {
      handleLimitedBenchOutput(doc, rssi, snr);
      return;
    }
  }

  if (protocolTypeIs(doc, "request_passport", nullptr) || protocolTypeIs(doc, "req_pp", nullptr)) {
    handleRequestPassport(doc, rssi, snr);
    return;
  }

  if (protocolTypeIs(doc, "request_status", nullptr) || protocolTypeIs(doc, "req_st", nullptr)) {
    ++status_rx_count_;
    if (!messageTargetsThisDevice(doc) && !kM19LoopbackEnabled) return;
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

  if (protocolTypeIs(doc, "set_tlm", nullptr)) {
    if (!messageTargetsThisDevice(doc) && !kM19LoopbackEnabled) return;
    JsonDocument body;
    const char* ratio = doc["tlm_ratio"] | doc["tr"] | doc["ratio"] | "";
    if (!ratio[0] && doc["p"].is<JsonObjectConst>()) {
      JsonObjectConst p = doc["p"].as<JsonObjectConst>();
      ratio = p["tlm_ratio"] | p["ratio"] | "";
    }
    body["tlm_ratio"] = ratio;
    String error;
    const bool ok = setTlmRatioFromJson(body, error);
    JsonDocument ack;
    ack["v"] = 1;
    ack["t"] = "tlm_ack";
    ack["mid"] = String("ta") + String(millis() % 1000000);
    if (isIdentityAssigned()) ack["vid"] = vehicle_id_;
    ack["hid"] = identity_record_.hardware_uid;
    ack["ack"] = nsuAckMid(doc);
    ack["ok"] = ok ? 1 : 0;
    ack["tr"] = tlmRatioIdToString(tlm_ratio_id_);
    ack["tlm_ratio"] = tlmRatioIdToString(tlm_ratio_id_);
    if (!ok && error.length() > 0) ack["rsn"] = error;
    sendJsonLine(ack, "tlm_ack", false);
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
  const LinkPresenceState tx_link = transmitterLinkState();
  doc["transmitter_connected"] = linkPresenceIsConnected(tx_link);
  doc["transmitter_link_state"] = linkPresenceToString(tx_link);
  doc["last_tx_id"] = last_tx_id_;
  doc["last_tx_packet_age_ms"] = last_tx_rx_ms_ > 0 ? (millis() - last_tx_rx_ms_) : -1;
  doc["tx_missed_heartbeats"] = tx_missed_heartbeats_;
  doc["tx_lost_failsafe"] = tx_lost_failsafe_;
  doc["rx_count"] = lora_.rxCount();
  doc["tx_count"] = lora_.txCount();
  doc["parse_errors"] = protocol_.parse_errors;
  doc["dropped_packet_too_large"] =
      protocol_.dropped_oversized_tx_count + protocol_.oversized_rx_count;
  doc["dropped_route_unknown"] = 0;
  doc["dropped_queue_full"] = 0;
  doc["last_drop_reason"] =
      protocol_.last_oversized_size > 0 ? "packet_too_large" : "";
  const NavStatus& nav_diag = navbus_.status();
  doc["last_packet_kind"] = nav_diag.last_rx_type;
  doc["last_packet_age_ms"] = nav_diag.heartbeat_age_ms;
  doc["mock_only"] = true;
  doc["m19_loopback_enabled"] = kM19LoopbackEnabled;
  doc["physical_output_enabled"] = false;
  if (kM19LoopbackEnabled) {
    doc["m19_loopback_banner"] = kM19LoopbackUiBanner;
    doc["loopback_rx_count"] = loopback_rx_count_;
    doc["loopback_echo_sent_count"] = loopback_echo_sent_count_;
    doc["loopback_echo_immediate_count"] = loopback_echo_immediate_count_;
    doc["loopback_reject_count"] = loopback_reject_count_;
    doc["last_loopback_seq"] = last_loopback_seq_;
    doc["last_loopback_reason"] = last_loopback_reason_;
    doc["last_trace_id"] = last_trace_id_;
    doc["ping_rx_count"] = ping_rx_count_;
    doc["pong_sent_count"] = pong_sent_count_;
    doc["status_rx_count"] = status_rx_count_;
    doc["radio_tx_echo_count"] = radio_tx_echo_count_;
    doc["radio_tx_fail_count"] = radio_tx_fail_count_;
    doc["echo_tx_fail_count"] = echo_tx_fail_count_;
    doc["p0_echo_sent_count"] = p0_echo_sent_count_;
    doc["snapshot_muted_for_loopback_count"] = snapshot_muted_for_loopback_count_;
    doc["loopback_echo_delay_ms_min"] = loopback_echo_delay_ms_min_;
    doc["loopback_echo_delay_ms_max"] = loopback_echo_delay_ms_max_;
    doc["loopback_echo_delay_ms_avg"] =
        loopback_echo_delay_samples_ > 0
            ? (loopback_echo_delay_sum_ms_ / loopback_echo_delay_samples_)
            : 0;
    doc["loopback_echo_priority"] = true;
    doc["loopback_echo_tx_guard_ms"] = static_cast<int>(kM19EchoTxGuardMs);
    doc["loopback_snapshot_mute_after_rx_ms"] = static_cast<int>(kM19SnapshotMuteAfterRxMs);
    doc["quiet_mode_active"] = quiet_mode_active_;
    doc["quiet_mode_enter_count"] = quiet_mode_enter_count_;
    doc["quiet_mode_exit_count"] = quiet_mode_exit_count_;
    doc["cad_attempt_count"] = lora_.cadAttemptCount();
    doc["cad_busy_count"] = lora_.cadBusyCount();
    doc["cad_clear_count"] = lora_.cadClearCount();
    doc["cad_hardware_active"] = cad_hardware_active_ && lora_.cadHardwareAvailable();
    doc["soft_lbt_active"] = soft_lbt_active_ || !lora_.cadHardwareAvailable();
    doc["echo_reply_delay_count"] = echo_reply_delay_count_;
    doc["echo_reply_sent_count"] = echo_reply_sent_count_;
    doc["echo_retry_duplicate_rx_count"] = echo_retry_duplicate_rx_count_;
    doc["veh_hb_deferred_quiet_count"] = veh_hb_deferred_quiet_count_;
    doc["snapshot_muted_quiet_count"] = snapshot_muted_quiet_count_;
    doc["status_deferred_quiet_count"] = status_deferred_quiet_count_;
    doc["cmd_echo_sent_clear_busy_count"] = cmd_echo_sent_clear_busy_count_;
  }
  doc["ap_active"] = ap_active_;
  doc["ap_ssid"] = buildApSsid();
  doc["identity_state"] = vehicleIdentityStateToString(identity_record_.identity_state);
  doc["hardware_uid"] = identity_record_.hardware_uid;
  doc["display_name"] = identity_record_.display_name;
  // Primary «подключён к станции»: identity ASSIGNED (bind+passport on NSU side).
  // Radio TX presence remains transmitter_connected (ONLINE|STALE).
  doc["station_connected"] = isIdentityAssigned();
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
  // Legacy web path — still blocked unless it passes guarded safe_config checks.
  return arduSetParamGuarded(id, value, type, /*bench_mode=*/true, /*operator_confirmed=*/true,
                             "safe_config", error, nullptr);
}

bool App::arduSetParamGuarded(const char* id, const float value, const int type,
                              const bool bench_mode, const bool operator_confirmed,
                              const char* safety_class, String& error, float* readback_out) {
  error = "";
  if (!fc_mavlink_.status().connected) {
    error = "fc_not_connected";
    return false;
  }
  const char* reject =
      ardu_safety::rejectGuardedParamSet(id, bench_mode, operator_confirmed, safety_class);
  if (reject) {
    error = reject;
    logger_.warn("ardu", reject);
    return false;
  }
  if (!fc_mavlink_.setParam(id, value, type, error)) {
    if (error.length() == 0) error = "param_set_failed";
    return false;
  }
  String rb_err;
  fc_mavlink_.requestParamByName(id, rb_err);
  delay(40);
  const FcParamEntry* entry = fc_mavlink_.findParam(id);
  if (readback_out) {
    *readback_out = entry ? entry->value : value;
  }
  logger_.info("ardu", "param_set_guarded_ok");
  return true;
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

void App::noteNavOutSuccess(const char* type, size_t bytes, uint32_t seq, bool has_lat_lon,
                            bool has_imu, double lat, double lon) {
  strncpy(last_nav_out_type_, type ? type : "", sizeof(last_nav_out_type_) - 1);
  last_nav_out_type_[sizeof(last_nav_out_type_) - 1] = '\0';
  last_nav_out_seq_ = seq;
  last_nav_out_ms_ = millis();
  last_nav_out_payload_bytes_ = bytes;
  last_nav_out_has_lat_lon_ = has_lat_lon;
  last_nav_out_has_imu_ = has_imu;
  last_nav_out_lat_ = has_lat_lon ? lat : 0.0;
  last_nav_out_lon_ = has_lat_lon ? lon : 0.0;
  last_nav_out_drop_reason_[0] = '\0';
}

void App::noteNavOutDrop(const char* type, size_t bytes, const char* reason) {
  strncpy(last_nav_out_type_, type ? type : "", sizeof(last_nav_out_type_) - 1);
  last_nav_out_type_[sizeof(last_nav_out_type_) - 1] = '\0';
  last_nav_out_ms_ = millis();
  last_nav_out_payload_bytes_ = bytes;
  strncpy(last_nav_out_drop_reason_, reason ? reason : "unknown",
          sizeof(last_nav_out_drop_reason_) - 1);
  last_nav_out_drop_reason_[sizeof(last_nav_out_drop_reason_) - 1] = '\0';
}

void App::getNavStatusJson(JsonDocument& doc) const {
  navbus_.toJson(doc);
  JsonObject outgoing = doc["outgoing_lora"].to<JsonObject>();
  const uint8_t denom = tlmRatioDenom();
  outgoing["nav_out_enabled"] = denom > 0;
  outgoing["policy"] = "elrs_tlm_ratio_ng_ni";
  outgoing["tlm_ratio"] = tlmRatioIdToString(tlm_ratio_id_);
  outgoing["tlm_ratio_denom"] = denom;
  outgoing["tlm_link_slot_ms"] = static_cast<unsigned long>(kTlmLinkSlotMs);
  outgoing["tlm_expected_hz"] =
      denom > 0 ? (1000.0f / static_cast<float>(kTlmLinkSlotMs * denom)) : 0.0f;
  outgoing["tlm_per_kind_hz"] =
      denom > 0 ? (1000.0f / static_cast<float>(kTlmLinkSlotMs * denom * 2)) : 0.0f;
  outgoing["tlm_link_nonce"] = tlm_link_nonce_;
  outgoing["tlm_slots_offered"] = tlm_slots_offered_;
  outgoing["tlm_slots_skipped_off"] = tlm_slots_skipped_off_;
  outgoing["compact_interval_ms"] =
      denom > 0 ? static_cast<unsigned long>(kTlmLinkSlotMs * denom) : 0UL;
  outgoing["per_kind_interval_ms"] =
      denom > 0 ? static_cast<unsigned long>(kTlmLinkSlotMs * denom * 2) : 0UL;
  outgoing["full_fallback_interval_ms"] =
      static_cast<unsigned long>(kNavFullFallbackIntervalMs);
  outgoing["max_packet_bytes"] = static_cast<unsigned long>(kMaxLoraPacketBytes);
  outgoing["ng_sent"] = nav_gps_tx_count_;
  outgoing["ni_sent"] = nav_imu_tx_count_;
  outgoing["full_sent"] = nav_full_tx_count_;
  outgoing["send_failures"] = nav_tx_fail_count_;
  outgoing["ng_last_bytes"] = static_cast<unsigned long>(nav_gps_last_bytes_);
  outgoing["ni_last_bytes"] = static_cast<unsigned long>(nav_imu_last_bytes_);
  outgoing["full_last_bytes"] = static_cast<unsigned long>(nav_full_last_bytes_);
  outgoing["next_kind"] = next_nav_compact_is_imu_ ? "ni" : "ng";
  outgoing["last_nav_out_type"] = last_nav_out_type_;
  outgoing["last_nav_out_seq"] = last_nav_out_seq_;
  outgoing["last_nav_out_age_ms"] =
      last_nav_out_ms_ ? static_cast<unsigned long>(millis() - last_nav_out_ms_) : 0UL;
  outgoing["last_nav_out_has_lat_lon"] = last_nav_out_has_lat_lon_;
  if (last_nav_out_has_lat_lon_) {
    outgoing["last_nav_out_lat"] = last_nav_out_lat_;
    outgoing["last_nav_out_lon"] = last_nav_out_lon_;
  }
  outgoing["last_nav_out_has_imu"] = last_nav_out_has_imu_;
  outgoing["last_nav_out_payload_bytes"] =
      static_cast<unsigned long>(last_nav_out_payload_bytes_);
  outgoing["last_nav_out_drop_reason"] = last_nav_out_drop_reason_;
}

bool App::setTlmRatioFromJson(JsonDocument& body, String& error) {
  const char* ratio = body["tlm_ratio"] | body["ratio"] | "";
  if (!ratio[0]) {
    error = "tlm_ratio required (off|std|1:2|1:4|1:8|1:16|1:32|1:64)";
    return false;
  }
  TlmRatioId id = TlmRatioId::Std;
  if (!tlmRatioIdFromString(ratio, &id)) {
    error = "unknown tlm_ratio";
    return false;
  }
  tlm_ratio_id_ = id;
  if (!saveTlmRatio()) {
    error = "nvs_save_failed";
    return false;
  }
  logger_.info("tlm", tlmRatioIdToString(tlm_ratio_id_));
  return true;
}

void App::loadTlmRatio() {
  Preferences prefs;
  if (!prefs.begin("radio", true)) {
    tlm_ratio_id_ = TlmRatioId::Std;
    return;
  }
  const uint8_t raw = prefs.getUChar("tlm_r", static_cast<uint8_t>(TlmRatioId::Std));
  prefs.end();
  if (raw > static_cast<uint8_t>(TlmRatioId::Std)) {
    tlm_ratio_id_ = TlmRatioId::Std;
  } else {
    tlm_ratio_id_ = static_cast<TlmRatioId>(raw);
  }
}

bool App::saveTlmRatio() {
  Preferences prefs;
  if (!prefs.begin("radio", false)) return false;
  const bool ok = prefs.putUChar("tlm_r", static_cast<uint8_t>(tlm_ratio_id_)) > 0;
  prefs.end();
  return ok;
}

bool App::consumeTelemetrySlot(const unsigned long now_ms) {
  // Advance at most one ELRS-style link slot per call (no TLM burst after stalls).
  if (last_tlm_slot_ms_ == 0) last_tlm_slot_ms_ = now_ms;
  if (now_ms - last_tlm_slot_ms_ < kTlmLinkSlotMs) return false;
  last_tlm_slot_ms_ += kTlmLinkSlotMs;
  if (now_ms - last_tlm_slot_ms_ >= (kTlmLinkSlotMs * 8)) {
    last_tlm_slot_ms_ = now_ms;  // resync after long stall / pause
  }
  ++tlm_link_nonce_;

  const uint8_t denom = tlmRatioDenom();
  if (denom == 0) {
    ++tlm_slots_skipped_off_;
    return false;
  }
  // Slot N where N % denom == 0 is a telemetry slot (one packet).
  if ((tlm_link_nonce_ % denom) != 0) return false;
  ++tlm_slots_offered_;
  return true;
}

void App::getVescStatusJson(JsonDocument& doc) const { vesc_.toJson(doc); }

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

void App::resetVescStats() { vesc_.resetStats(); }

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
  JsonObject nav_tx = doc["navigation_tx"].to<JsonObject>();
  nav_tx["policy"] = "alternating_ng_ni";
  nav_tx["ng_sent"] = nav_gps_tx_count_;
  nav_tx["ni_sent"] = nav_imu_tx_count_;
  nav_tx["full_sent"] = nav_full_tx_count_;
  nav_tx["send_failures"] = nav_tx_fail_count_;
  nav_tx["ng_last_bytes"] = static_cast<unsigned long>(nav_gps_last_bytes_);
  nav_tx["ni_last_bytes"] = static_cast<unsigned long>(nav_imu_last_bytes_);
  nav_tx["full_last_bytes"] = static_cast<unsigned long>(nav_full_last_bytes_);
  JsonDocument protoDoc;
  protocol_.toJson(protoDoc);
  doc["protocol"].set(protoDoc);
}

void App::getBlocksDiagJson(JsonDocument& doc) const {
  // Read-only connected-blocks diagnostics for Web UI (no control / no FC writes).
  const GpsUartStatus& gps = gps_uart_.status();
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  const NavStatus& nav = navbus_.status();
  const unsigned long now = millis();

  doc["schema_version"] = 1;
  doc["hardware_uid"] = identity_record_.hardware_uid;
  if (isIdentityAssigned()) doc["vehicle_id"] = vehicle_id_;
  doc["tx_linked"] = isTransmitterConnected();

  JsonObject nav_blk = doc["navigation"].to<JsonObject>();
  if (gps.enabled) {
    const bool bytes = gps.rx_bytes > 0;
    const bool sentences = gps.valid_sentence_count > 0;
    const char* state = "неизвестно";
    const char* reason_ru = "протокол не определён";
    if (!gps.configured) {
      state = "не подключён";
      reason_ru = "порт не настроен";
    } else if (!bytes) {
      state = "не подключён";
      reason_ru = "нет ответа от устройства";
    } else if (!sentences) {
      state = "ошибка";
      reason_ru = "протокол не определён";
    } else if (gps.has_fix) {
      state = "подключён";
      reason_ru = "";
    } else {
      state = "подключён";
      reason_ru = "ожидание GPS fix";
    }
    nav_blk["state"] = state;
    nav_blk["state_code"] = gps.has_fix ? "connected" : (bytes ? "no_fix" : "not_connected");
    nav_blk["bus"] = "UART";
    nav_blk["port"] = "UART2";
    nav_blk["uart_num"] = gps.uart_num;
    nav_blk["rx_pin"] = gps.rx_pin;
    nav_blk["tx_pin"] = gps.tx_pin;
    nav_blk["baudrate"] = gps.baud;
    nav_blk["protocol"] = "NMEA";
    nav_blk["last_message"] = sentences ? "NMEA" : (bytes ? "uart_bytes" : "none");
    nav_blk["gps_fix"] = gps.has_fix;
    nav_blk["satellites"] = gps.sats;
    if (gps.has_fix) {
      nav_blk["latitude"] = gps.lat;
      nav_blk["longitude"] = gps.lon;
      nav_blk["speed_mps"] = gps.speed_mps;
      nav_blk["course_deg"] = gps.course_deg;
    }
    nav_blk["last_seen_ms"] = gps.last_byte_ms;
    nav_blk["last_seen_age_ms"] = gps.last_byte_ms ? (now - gps.last_byte_ms) : 0;
    nav_blk["rx_bytes"] = gps.rx_bytes;
    nav_blk["reason"] = navReasonCode(gps, fc);
    if (reason_ru[0]) nav_blk["reason_ru"] = reason_ru;
  } else if (fc.enabled) {
    nav_blk["state"] = fc.connected ? "подключён" : "не подключён";
    nav_blk["state_code"] = fc.connected ? "connected" : "not_connected";
    nav_blk["bus"] = "MAVLink";
    nav_blk["port"] = "UART1";
    nav_blk["baudrate"] = fc.baud;
    nav_blk["protocol"] = "MAVLink2/GPS";
    nav_blk["last_message"] = fc.connected ? "GPS_RAW_INT" : "none";
    nav_blk["gps_fix"] = fc.gps_fix_type >= 2;
    nav_blk["satellites"] = fc.gps_sats;
    nav_blk["last_seen_ms"] = fc.last_heartbeat_ms;
    nav_blk["reason"] = navReasonCode(gps, fc);
    if (!fc.connected) nav_blk["reason_ru"] = "не получен heartbeat";
    else if (fc.gps_fix_type < 2) nav_blk["reason_ru"] = "ожидание GPS fix";
  } else {
    nav_blk["state"] = "не подключён";
    nav_blk["state_code"] = "not_connected";
    nav_blk["bus"] = "unknown";
    nav_blk["protocol"] = "unknown";
    nav_blk["reason"] = "port_not_configured";
    nav_blk["reason_ru"] = "порт не настроен";
  }
  if (nav.connected) {
    nav_blk["navbus_seen"] = true;
    nav_blk["navbus_last_ms"] = nav.last_hb_ms;
  }

  JsonObject fc_blk = doc["flight_controller"].to<JsonObject>();
  if (!fc.enabled) {
    fc_blk["state"] = "не подключён";
    fc_blk["state_code"] = "not_connected";
    fc_blk["reason"] = "port_not_configured";
    fc_blk["reason_ru"] = "порт не настроен";
  } else if (!fc.connected) {
    fc_blk["state"] = "не подключён";
    fc_blk["state_code"] = "not_connected";
    fc_blk["reason"] = "heartbeat_not_seen";
    fc_blk["reason_ru"] = "MAVLink heartbeat не получен";
  } else {
    fc_blk["state"] = "подключён";
    fc_blk["state_code"] = "connected";
    fc_blk["reason"] = "";
  }
  fc_blk["bus"] = "UART/MAVLink";
  fc_blk["port"] = "UART1";
  fc_blk["uart_num"] = fc.uart_num;
  fc_blk["rx_pin"] = fc.rx_pin;
  fc_blk["tx_pin"] = fc.tx_pin;
  fc_blk["baudrate"] = fc.baud;
  fc_blk["mavlink_heartbeat_seen"] = fc.connected;
  fc_blk["sysid"] = fc.mav_sysid;
  fc_blk["compid"] = fc.mav_compid;
  fc_blk["mode"] = fc.custom_mode;
  fc_blk["armed_readonly"] = fc.armed;
  if (fc.battery_voltage_v > 0.0f) fc_blk["battery_voltage"] = fc.battery_voltage_v;
  if (fc.battery_remaining_pct >= 0) fc_blk["battery_percent"] = fc.battery_remaining_pct;
  fc_blk["last_seen_ms"] = fc.last_heartbeat_ms;
  fc_blk["last_seen_age_ms"] = fc.heartbeat_age_ms;
  fc_blk["rx_bytes"] = fc.rx_bytes;
  if (fc.last_error.length() > 0) fc_blk["error"] = fc.last_error;

  JsonArray peri = doc["peripherals"].to<JsonArray>();
  {
    JsonObject d = peri.add<JsonObject>();
    d["device_id"] = "gps0";
    d["device_type"] = "gps";
    d["bus"] = "uart";
    d["status"] = (gps.enabled && (gps.gps_ok || gps.rx_bytes > 0)) ? "ok" : "not_connected";
    d["last_seen_ms"] = gps.last_byte_ms;
    if (!(gps.enabled && (gps.gps_ok || gps.rx_bytes > 0))) {
      d["reason_ru"] = gps.enabled ? "нет ответа от устройства" : "порт не настроен";
    }
  }
  {
    JsonObject d = peri.add<JsonObject>();
    d["device_id"] = "fc0";
    d["device_type"] = "flight_controller";
    d["bus"] = "mavlink";
    d["status"] = fc.connected ? "ok" : "not_connected";
    d["last_seen_ms"] = fc.last_heartbeat_ms;
    if (!fc.connected) d["reason_ru"] = "не получен heartbeat";
  }
  if (kPico2SensorEnabled) {
    JsonObject d = peri.add<JsonObject>();
    d["device_id"] = "mag0";
    d["device_type"] = "compass";
    d["bus"] = "uart";
    const bool seen = pico2_sensor_.isSeen(now);
    d["status"] = seen ? "ok" : "not_connected";
    if (!seen) d["reason_ru"] = "нет ответа от устройства";
  }
}

const char* App::navReasonCode(const GpsUartStatus& gps, const FcMavlinkStatus& fc) const {
  if (gps.enabled) {
    if (!gps.configured) return "port_not_configured";
    if (gps.rx_bytes == 0) return "no_data";
    if (gps.valid_sentence_count == 0) return "protocol_not_detected";
    if (!gps.has_fix) return "waiting_fix";
    return "";
  }
  if (!fc.enabled) return "port_not_configured";
  if (!fc.connected) return "heartbeat_not_seen";
  if (fc.gps_fix_type < 2) return "waiting_fix";
  return "";
}

const char* App::fcReasonCode(const FcMavlinkStatus& fc) const {
  if (!fc.enabled) return "port_not_configured";
  if (!fc.connected) return "heartbeat_not_seen";
  if (fc.rx_bytes > 0 && fc.mav_sysid == 0) return "protocol_not_detected";
  return "";
}

void App::maybeLogHardwareDetect() {
  const unsigned long now = millis();
  if (now - last_snap_debug_ms_ < kSnapDebugIntervalMs) return;
  last_snap_debug_ms_ = now;

  const GpsUartStatus& gps = gps_uart_.status();
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  const bool nav_ok =
      (gps.enabled && (gps.gps_ok || gps.rx_bytes > 0 || gps.valid_sentence_count > 0)) ||
      (!gps.enabled && fc.connected && fc.gps_fix_type >= 2);
  const bool fc_ok = fc.connected;
  const bool fc_hb = fc.last_heartbeat_ms > 0;

  if (nav_ok != last_nav_detect_ok_ || !nav_ok) {
    if (nav_ok) {
      logger_.info("snap", "NAV_DETECT_OK");
    } else {
      char msg[64];
      snprintf(msg, sizeof(msg), "NAV_DETECT_FAIL %s", navReasonCode(gps, fc));
      logger_.warn("snap", msg);
    }
  }
  last_nav_detect_ok_ = nav_ok;

  if (fc_ok != last_fc_detect_ok_ || !fc_ok) {
    if (fc_ok) {
      logger_.info("snap", "FC_DETECT_OK");
    } else {
      char msg[64];
      snprintf(msg, sizeof(msg), "FC_DETECT_FAIL %s", fcReasonCode(fc));
      logger_.warn("snap", msg);
    }
  }
  last_fc_detect_ok_ = fc_ok;

  if (fc_hb && !last_fc_hb_seen_) {
    logger_.info("snap", "FC_HEARTBEAT_SEEN");
  }
  last_fc_hb_seen_ = fc_hb;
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
  if (!to[0] || strcasecmp(to, "unknown") == 0 || strcasecmp(to, "fleet") == 0) return true;
  if (isIdentityAssigned()) return strcasecmp(to, vehicle_id_.c_str()) == 0;
  // Bench / unassigned: empty vehicle_id must not drop directed diagnostic traffic.
  if (vehicle_id_.length() == 0) return true;
  return strcasecmp(to, vehicle_id_.c_str()) == 0;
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
  // platform/role filled below in R5 blocks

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

  // R5 schema blocks (platform / propulsion / controller / peripherals).
  p["schema_version"] = 2;
  JsonObject identity = p["identity"].to<JsonObject>();
  if (isIdentityAssigned()) identity["vehicle_id"] = vehicle_id_;
  else identity["vehicle_id"].set(nullptr);
  identity["hardware_uid"] = identity_record_.hardware_uid;
  identity["identity_state"] = vehicleIdentityStateToString(identity_record_.identity_state);
  identity["mavlink_system_id"] = fc.mav_sysid;

  JsonObject platform = p["platform"].to<JsonObject>();
  const char* plat = passport_config_.platform_type[0] ? passport_config_.platform_type
                                                       : identity_record_.vehicle_type;
  platform["platform_type"] = plat && plat[0] ? plat : "unknown";
  if (identity_record_.display_name[0]) platform["display_name"] = identity_record_.display_name;
  platform["frame_type"] = nullptr;

  JsonObject propulsion = p["propulsion"].to<JsonObject>();
  propulsion["motor_count"] = passport_config_.motor_count;
  propulsion["motor_type"] = passport_config_.motor_type;
  propulsion["motor_model"] = passport_config_.motor_model;
  propulsion["motor_power"] = passport_config_.motor_power;
  propulsion["esc_type"] = passport_config_.esc_type;
  propulsion["esc_model"] = passport_config_.esc_model;
  propulsion["notes"] = passport_config_.notes;
  JsonArray motors = propulsion["motors"].to<JsonArray>();
  const int mc = passport_config_.motor_count > 0 ? passport_config_.motor_count : 0;
  for (int i = 0; i < mc && i < 4; ++i) {
    JsonObject m = motors.add<JsonObject>();
    m["index"] = i + 1;
    m["motor_type"] = passport_config_.motor_type;
    m["motor_model"] = passport_config_.motor_model;
    m["motor_power"] = passport_config_.motor_power;
  }

  JsonObject ctrl_block = p["controller_block"].to<JsonObject>();
  ctrl_block["controller_name"] =
      passport_config_.controller_name[0] ? passport_config_.controller_name : "commander";
  ctrl_block["controller_model"] = "";
  ctrl_block["controller_notes"] = "";
  ctrl_block["firmware"] = kFirmwareVersion;
  ctrl_block["board"] = "heltec_wifi_lora_32_V3";
  // Also mirror into controller.name for ARGO parsers.
  controller["controller_name"] = ctrl_block["controller_name"];
  controller["name"] = ctrl_block["controller_name"];

  fillPeripheralsDiscovery(p["peripherals"].to<JsonObject>());

  JsonObject inv = p["control_inventory"].to<JsonObject>();
  inv["steering_channel"] = nullptr;
  inv["throttle_channel"] = nullptr;
  inv["safety"] = safety;
  inv["failsafe"] = JsonObject();

  JsonObject timestamps = p["timestamps"].to<JsonObject>();
  timestamps["passport_built_at_ms"] = millis();
  timestamps["config_updated_at_ms"] = passport_config_.updated_at_ms;

  p["raw"] = JsonObject();  // reserved; compact radio frame may omit
}

void App::fillPeripheralsDiscovery(JsonObject peripherals) const {
  JsonArray devices = peripherals["devices"].to<JsonArray>();
  const GpsUartStatus& gps = gps_uart_.status();
  {
    JsonObject d = devices.add<JsonObject>();
    d["device_id"] = "gps0";
    d["device_type"] = "gps";
    d["bus"] = "uart";
    d["address"] = nullptr;
    d["port"] = "UART2";
    d["model"] = gps.enabled ? "NMEA" : "unknown";
    d["firmware"] = nullptr;
    d["status"] = gps.enabled ? (gps.has_fix ? "ok" : "no_fix") : "not_available";
    d["last_seen"] = gps.enabled ? millis() : 0;
    d["capabilities"] = JsonArray();
  }
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  {
    JsonObject d = devices.add<JsonObject>();
    d["device_id"] = "fc0";
    d["device_type"] = "unknown";
    d["bus"] = "mavlink";
    d["port"] = "UART1";
    d["model"] = fc.connected ? "ArduPilot" : "unknown";
    d["status"] = fc.connected ? "ok" : "not_available";
    d["last_seen"] = fc.connected ? millis() : 0;
  }
  if (kPico2SensorEnabled) {
    JsonObject d = devices.add<JsonObject>();
    d["device_id"] = "mag0";
    d["device_type"] = "compass";
    d["bus"] = "uart";
    d["model"] = "MLX90393";
    d["status"] = pico2_sensor_.isSeen(millis()) ? "ok" : "not_available";
    d["last_seen"] = pico2_sensor_.isSeen(millis()) ? millis() : 0;
  }
}

void App::sendPassportSnapshot(const char* ack_mid, const int rssi, const float snr) {
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "passport_snapshot";
  doc["mid"] = String("ps-") + String(millis());
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  doc["ids"] = vehicleIdentityStateToString(identity_record_.identity_state);
  doc["sch"] = 2;
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  fillPassportPayload(doc["p"].to<JsonObject>(), rssi, snr);
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  doc["fc"] = fc.connected;
  if (sendJsonLine(doc, "passport", false)) {
    last_auto_passport_ms_ = millis();
    logger_.info("snap", "PASSPORT_SENT");
    return;
  }
  // LoRa MTU: fall back to compact identity-only frame so ARGO still sees the device.
  JsonDocument compact;
  compact["v"] = 1;
  compact["t"] = "passport";
  compact["mid"] = String("ps-c-") + String(millis());
  if (isIdentityAssigned()) compact["vid"] = vehicle_id_;
  compact["hid"] = identity_record_.hardware_uid;
  compact["ids"] = vehicleIdentityStateToString(identity_record_.identity_state);
  compact["sch"] = 2;
  if (ack_mid && ack_mid[0]) compact["ack"] = ack_mid;
  compact["fc"] = fc.connected;
  JsonObject p = compact["p"].to<JsonObject>();
  p["schema_version"] = 2;
  p["hardware_uid"] = identity_record_.hardware_uid;
  p["identity_state"] = vehicleIdentityStateToString(identity_record_.identity_state);
  if (isIdentityAssigned()) p["vehicle_id"] = vehicle_id_;
  else p["vehicle_id"].set(nullptr);
  p["vehicle_type"] =
      passport_config_.platform_type[0] ? passport_config_.platform_type : identity_record_.vehicle_type;
  JsonObject platform = p["platform"].to<JsonObject>();
  platform["platform_type"] = p["vehicle_type"];
  JsonObject safety = p["safety"].to<JsonObject>();
  safety["control_allowed"] = false;
  safety["manual_control_allowed"] = false;
  if (sendJsonLine(compact, "passport", false)) {
    last_auto_passport_ms_ = millis();
    logger_.info("snap", "PASSPORT_SENT");
    logger_.warn("passport", "passport_compact_fallback");
  } else {
    logger_.warn("passport", "passport_oversize");
  }
}

void App::sendNavigationGpsCompact() {
  // GPS-only air frame. Coordinates are included only for a real, valid fix;
  // in particular, a no-fix sample can never synthesize the 0/0 position.
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "ng";
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  else doc["hid"] = identity_record_.hardware_uid;

  const GpsUartStatus& gps = gps_uart_.status();
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  const NavStatus& nav = navbus_.status();
  const bool nav_coordinates =
      nav.connected && nav.gps_has_fix && nav.gps_location_valid &&
      (nav.lat != 0.0 || nav.lon != 0.0);
  const bool uart_coordinates =
      gps.enabled && gps.configured && gps.has_fix && gps.valid_location &&
      (gps.lat != 0.0 || gps.lon != 0.0);

  if (nav_coordinates) {
    doc["src"] = "navbus";
    doc["f"] = true;
    doc["fix"] = nav.gps_fix;
    doc["sats"] = nav.gps_sats;
    doc["q"] = nav.gps_seq;
    doc["u"] = nav.gps_source_uptime_ms;
    doc["a"] = nav.gps_age_ms;
    doc["lat"] = nav.lat;
    doc["lon"] = nav.lon;
  } else if (uart_coordinates) {
    doc["src"] = "uart";
    doc["f"] = true;
    doc["fix"] = gps.fix_type;
    doc["sats"] = gps.sats;
    doc["a"] = gps.age_ms;
    doc["lat"] = gps.lat;
    doc["lon"] = gps.lon;
  } else if (nav.connected) {
    doc["src"] = "navbus";
    doc["f"] = false;
    doc["fix"] = nav.gps_fix;
    doc["sats"] = nav.gps_sats;
    doc["q"] = nav.gps_seq;
    doc["u"] = nav.gps_source_uptime_ms;
    doc["a"] = nav.gps_age_ms;
  } else if (gps.enabled) {
    doc["src"] = "uart";
    doc["f"] = false;
    doc["fix"] = gps.fix_type;
    doc["sats"] = gps.sats;
    doc["a"] = gps.age_ms;
  } else {
    doc["src"] = "fc_mavlink";
    // FC currently supplies fix health but no coordinates; never fabricate them.
    doc["f"] = false;
    doc["fix"] = fc.gps_fix_type;
    doc["sats"] = fc.gps_sats;
  }

  nav_gps_last_bytes_ = measureJson(doc);
  last_nav_compact_ms_ = millis();
  const bool has_lat_lon = !doc["lat"].isNull() && !doc["lon"].isNull();
  const uint32_t seq = doc["q"] | 0U;
  if (nav_gps_last_bytes_ > kMaxLoraPacketBytes) {
    ++nav_tx_fail_count_;
    noteNavOutDrop("ng", nav_gps_last_bytes_, "packet_too_large");
    logger_.warn("snap", "NAV_GPS_COMPACT_FAIL");
  } else if (sendJsonLine(doc, "ng", false)) {
    ++nav_gps_tx_count_;
    noteNavOutSuccess("ng", nav_gps_last_bytes_, seq, has_lat_lon, false,
                      doc["lat"] | 0.0, doc["lon"] | 0.0);
  } else {
    ++nav_tx_fail_count_;
    noteNavOutDrop("ng", nav_gps_last_bytes_,
                   isTransmitterConnected() ? "radio_busy_or_cad" : "tx_not_linked");
    logger_.warn("snap", "NAV_GPS_COMPACT_FAIL");
  }
}

void App::sendNavigationImuCompact() {
  // IMU cadence is deliberately independent of GPS availability/fix state.
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "ni";
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  else doc["hid"] = identity_record_.hardware_uid;
  const NavStatus& nav = navbus_.status();
  doc["ok"] = nav.imu_ok;
  doc["a"] = nav.heartbeat_age_ms;
  if (nav.imu_ok) {
    doc["r"] = nav.roll_deg;
    doc["p"] = nav.pitch_deg;
    doc["y"] = nav.yaw_deg;
  }

  nav_imu_last_bytes_ = measureJson(doc);
  last_nav_compact_ms_ = millis();
  const bool has_imu = nav.imu_ok && !doc["r"].isNull() && !doc["p"].isNull() && !doc["y"].isNull();
  if (nav_imu_last_bytes_ > kMaxLoraPacketBytes) {
    ++nav_tx_fail_count_;
    noteNavOutDrop("ni", nav_imu_last_bytes_, "packet_too_large");
    logger_.warn("snap", "NAV_IMU_COMPACT_FAIL");
  } else if (sendJsonLine(doc, "ni", false)) {
    ++nav_imu_tx_count_;
    noteNavOutSuccess("ni", nav_imu_last_bytes_, 0U, false, has_imu, 0.0, 0.0);
  } else {
    ++nav_tx_fail_count_;
    noteNavOutDrop("ni", nav_imu_last_bytes_,
                   isTransmitterConnected() ? "radio_busy_or_cad" : "tx_not_linked");
    logger_.warn("snap", "NAV_IMU_COMPACT_FAIL");
  }
}

void App::sendNavigationSnapshot(const char* ack_mid) {
  // Compact LoRa frame (<220B). TX expands to navigation_snapshot for ARGO.
  // Always emit — even not_connected / no_fix — with reason code. No control.
  // R5.2: include IMU summary so ARGO Navigation is partial (not missing) without GPS.
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "nav_snap";
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  else doc["hid"] = identity_record_.hardware_uid;
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  const GpsUartStatus& gps = gps_uart_.status();
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  const NavStatus& nav = navbus_.status();
  const char* reason = "";
  const bool nav_fix_valid =
      nav.connected && nav.gps_has_fix && nav.gps_location_valid &&
      (nav.lat != 0.0 || nav.lon != 0.0);
  const bool uart_fix_valid =
      gps.enabled && gps.configured && gps.has_fix && gps.valid_location &&
      (gps.lat != 0.0 || gps.lon != 0.0);
  const bool fc_fix_valid = fc.enabled && fc.connected && fc.gps_fix_type >= 2;
  if (nav_fix_valid) {
    doc["src"] = "navbus";
    doc["st"] = nav.gps_fix >= 3 ? "fix_3d" : "fix_2d";
    doc["fx"] = true;
    doc["fix"] = nav.gps_fix;
    doc["sats"] = nav.gps_sats;
    doc["q"] = nav.gps_seq;
    doc["u"] = nav.gps_source_uptime_ms;
    doc["a"] = nav.gps_age_ms;
    doc["lat"] = nav.lat;
    doc["lon"] = nav.lon;
  } else if (uart_fix_valid) {
    doc["src"] = "uart";
    doc["st"] = gps.fix_type >= 3 ? "fix_3d" : "fix_2d";
    doc["fx"] = true;
    doc["fix"] = gps.fix_type;
    doc["sats"] = gps.sats;
    doc["a"] = gps.age_ms;
    doc["lat"] = gps.lat;
    doc["lon"] = gps.lon;
  } else if (fc_fix_valid) {
    doc["src"] = "fc_mavlink";
    doc["st"] = fc.gps_fix_type >= 3 ? "fix_3d" : "fix_2d";
    doc["fx"] = true;
    doc["fix"] = fc.gps_fix_type;
    doc["sats"] = fc.gps_sats;
  } else if (nav.connected) {
    doc["src"] = "navbus";
    doc["st"] = "no_fix";
    doc["fx"] = false;
    doc["fix"] = nav.gps_fix;
    doc["sats"] = nav.gps_sats;
    doc["q"] = nav.gps_seq;
    doc["u"] = nav.gps_source_uptime_ms;
    doc["a"] = nav.gps_age_ms;
    reason = "waiting_fix";
  } else if (gps.enabled) {
    doc["src"] = "uart";
    doc["fx"] = false;
    doc["fix"] = gps.fix_type;
    doc["sats"] = gps.sats;
    doc["a"] = gps.age_ms;
    if (!gps.configured) {
      doc["st"] = "not_connected";
      reason = "port_not_configured";
    } else if (!gps.gps_ok && gps.rx_bytes == 0) {
      doc["st"] = "not_connected";
      reason = "no_data";
    } else if (gps.rx_bytes > 0 && gps.valid_sentence_count == 0) {
      doc["st"] = "not_connected";
      reason = "protocol_not_detected";
    } else {
      doc["st"] = "no_fix";
      reason = "waiting_fix";
    }
  } else {
    doc["src"] = "fc_mavlink";
    doc["fx"] = false;
    if (!fc.enabled) {
      doc["st"] = "not_connected";
      reason = "port_not_configured";
    } else if (!fc.connected) {
      doc["st"] = "not_connected";
      reason = "heartbeat_not_seen";
    } else {
      doc["st"] = "no_fix";
      reason = "waiting_fix";
    }
    doc["fix"] = fc.gps_fix_type;
    doc["sats"] = fc.gps_sats;
  }
  // IMU from NavBus — partial navigation even without GPS fix.
  if (nav.connected || nav.imu_ok) {
    doc["imu"] = nav.imu_ok;
    if (nav.imu_ok) {
      doc["yaw"] = nav.yaw_deg;
      doc["roll"] = nav.roll_deg;
      doc["pitch"] = nav.pitch_deg;
      const char* st = doc["st"] | "";
      if (!st[0] || strcmp(st, "not_connected") == 0 || strcmp(st, "unknown") == 0) {
        doc["st"] = "partial";
        reason = "";
      }
    }
  }
  if (reason[0]) doc["rsn"] = reason;
  nav_full_last_bytes_ = measureJson(doc);
  const bool has_lat_lon = !doc["lat"].isNull() && !doc["lon"].isNull();
  const bool has_imu = !doc["yaw"].isNull() || !doc["roll"].isNull() || !doc["pitch"].isNull();
  const uint32_t seq = doc["q"] | 0U;
  if (nav_full_last_bytes_ > kMaxLoraPacketBytes) {
    ++nav_tx_fail_count_;
    noteNavOutDrop("nav_snap", nav_full_last_bytes_, "packet_too_large");
  } else if (sendJsonLine(doc, "nav_snap", false)) {
    last_nav_snapshot_ms_ = millis();
    ++nav_full_tx_count_;
    noteNavOutSuccess("nav_snap", nav_full_last_bytes_, seq, has_lat_lon, has_imu,
                      doc["lat"] | 0.0, doc["lon"] | 0.0);
    char msg[48];
    snprintf(msg, sizeof(msg), "NAV_SUMMARY_SENT %s", reason[0] ? reason : "ok");
    logger_.info("snap", msg);
  } else if (!isTransmitterConnected()) {
    ++nav_tx_fail_count_;
    noteNavOutDrop("nav_snap", nav_full_last_bytes_, "tx_not_linked");
    logger_.warn("snap", "NAV_SNAP_FAIL tx_not_linked");
  } else {
    ++nav_tx_fail_count_;
    noteNavOutDrop("nav_snap", nav_full_last_bytes_, "radio_busy_or_cad");
  }
}

void App::sendFlightControllerSnapshot(const char* ack_mid) {
  // Compact LoRa FC snapshot. Always emit connected|not_connected + reason. No PARAM_SET.
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "fc_snap";
  doc["mid"] = String("f") + String(millis() % 1000000);
  doc["ts"] = millis();
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  const char* reason = fcReasonCode(fc);
  doc["st"] = fc.connected ? "connected" : "not_connected";
  doc["fc"] = fc.connected;
  if (reason[0]) doc["rsn"] = reason;
  if (fc.connected) {
    if (fc.mav_sysid) doc["sysid"] = fc.mav_sysid;
    if (fc.mav_compid) doc["compid"] = fc.mav_compid;
    doc["mode"] = fc.custom_mode;
    doc["arm"] = fc.armed;
    doc["fix"] = fc.gps_fix_type;
    doc["sats"] = fc.gps_sats;
    if (fc.battery_voltage_v > 0.0f) doc["bat"] = fc.battery_voltage_v;
    if (fc.battery_current_a != 0.0f) doc["cur"] = fc.battery_current_a;
    if (fc.battery_remaining_pct >= 0) doc["pct"] = fc.battery_remaining_pct;
  }
  if (sendJsonLine(doc, "fc_snap", false)) {
    last_fc_snapshot_ms_ = millis();
    char msg[48];
    snprintf(msg, sizeof(msg), "FC_SUMMARY_SENT %s", reason[0] ? reason : "ok");
    logger_.info("snap", msg);
  } else if (!isTransmitterConnected()) {
    logger_.warn("snap", "FC_SNAP_FAIL tx_not_linked");
  }
}

void App::sendVescTelemetrySnapshot(const char* ack_mid) {
  // Compact LoRa VESC telemetry (vt). Telemetry/config only — no motor commands.
  // Keep serialized size under ~180–220 bytes (kMaxLoraPacketBytes).
  JsonDocument doc;
  vesc_.fillCompactVt(doc.to<JsonObject>());
  doc["mid"] = String("v") + String(millis() % 100000);
  // Prefer short vehicle id; omit bulky hid when vid already present to stay under budget.
  if (isIdentityAssigned()) {
    char vid_short[13];
    strlcpy(vid_short, vehicle_id_.c_str(), sizeof(vid_short));
    doc["vid"] = vid_short;
  } else if (identity_record_.hardware_uid[0]) {
    const char* hid = identity_record_.hardware_uid;
    const size_t n = strlen(hid);
    doc["hid"] = (n > 8) ? (hid + (n - 8)) : hid;
  }
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  const VescStatus& vs = vesc_.status();
  if (!vs.online) doc["st"] = "stale";
  if (sendJsonLine(doc, "vt", false)) {
    last_vesc_snap_ms_ = millis();
    last_vesc_fault_sent_ = vs.fault_code;
    last_vesc_config_session_sent_ = vs.config_session;
    logger_.info("snap", "VESC_VT_SENT");
  } else if (!isTransmitterConnected()) {
    logger_.warn("snap", "VESC_VT_FAIL tx_not_linked");
  }
}

void App::sendPeripheralsSnapshot(const char* ack_mid) {
  // Compact peri flags — full device list would exceed LoRa MTU.
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "peri_snap";
  doc["mid"] = String("p") + String(millis() % 1000000);
  doc["ts"] = millis();
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  const GpsUartStatus& gps = gps_uart_.status();
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  doc["g"] = gps.enabled && (gps.gps_ok || gps.rx_bytes > 0);
  doc["f"] = fc.connected;
  if (kPico2SensorEnabled) {
    doc["m"] = pico2_sensor_.isSeen(millis());
  }
  if (!(doc["g"] | false) && !(doc["f"] | false)) {
    doc["rsn"] = "no_data";
  }
  if (sendJsonLine(doc, "peri_snap", false)) {
    last_peri_snapshot_ms_ = millis();
    logger_.info("snap", "PERI_SNAP_SENT");
  }
}

void App::maybeSendRuntimeSnapshots() {
  // Throttled read-only snapshots toward TX→ARGO. Never sends control / bind_req.
  // ELRS-style: veh_hb (link presence) is independent; sensor TLM only on ratio slots.
  const unsigned long now = millis();
  if (last_nav_snapshot_ms_ == 0) last_nav_snapshot_ms_ = now;

  const uint8_t denom = tlmRatioDenom();
  const bool rich_ratio = denom > 0 && denom <= 4;
  if (consumeTelemetrySlot(now)) {
    // Primary HUD path: alternating compact GPS / IMU (like CRSF GPS + Attitude).
    if (next_nav_compact_is_imu_) sendNavigationImuCompact();
    else sendNavigationGpsCompact();
    next_nav_compact_is_imu_ = !next_nav_compact_is_imu_;
    ++tlm_compact_slot_count_;

    // Secondary sensors only on rich ratios and every Nth compact slot.
    if (rich_ratio && isTransmitterConnected() && !quiet_mode_active_ &&
        !m19ShouldDeferUnsolicitedTx() &&
        (tlm_compact_slot_count_ % kTlmSecondaryEveryCompactSlots) == 0) {
      const uint32_t secondary = tlm_compact_slot_count_ / kTlmSecondaryEveryCompactSlots;
      switch (secondary % 4) {
        case 0:
          if (now - last_fc_snapshot_ms_ >= kFcSnapshotIntervalMs) {
            sendFlightControllerSnapshot(nullptr);
          }
          break;
        case 1:
          if (now - last_peri_snapshot_ms_ >= kPeriSnapshotIntervalMs) {
            sendPeripheralsSnapshot(nullptr);
          }
          break;
        case 2: {
          const VescStatus& vs = vesc_.status();
          if ((vs.online || vesc_.telemetryFresh(now)) &&
              (now - last_vesc_snap_ms_ >= kVescSnapshotIntervalMs)) {
            sendVescTelemetrySnapshot(nullptr);
          }
          break;
        }
        default:
          if (now - last_nav_snapshot_ms_ >= kNavFullFallbackIntervalMs) {
            sendNavigationSnapshot(nullptr);
          }
          break;
      }
    }
  }

  if (!isTransmitterConnected()) return;

  // Immediate VESC fault / config-session alerts (telemetry only; never motor cmds).
  const bool vesc_fault_event = vesc_.faultChanged();
  const bool vesc_cfg_event = vesc_.configSessionChanged();
  if (vesc_fault_event || vesc_cfg_event) {
    sendVescTelemetrySnapshot(nullptr);
  }

  if (quiet_mode_active_) {
    ++snapshot_muted_quiet_count_;
    return;
  }
  if (m19ShouldDeferUnsolicitedTx()) {
    if (m19SnapshotMutedForLoopback()) ++snapshot_muted_for_loopback_count_;
    return;
  }

  // Sparse full fallback when ratio is on but not rich (std / 1:8+): still rare.
  if (denom > 0 && !rich_ratio &&
      (now - last_nav_snapshot_ms_ >= kNavFullFallbackIntervalMs)) {
    sendNavigationSnapshot(nullptr);
  }
}

bool App::m19ShouldDeferUnsolicitedTx() const {
  // After any LoRa RX from TX, stay in RX so loopback/ping are not missed.
  if (!kM19LoopbackEnabled) return false;
  if (last_tx_rx_ms_ == 0) return false;
  if ((millis() - last_tx_rx_ms_) < kM19RxQuietMs) return true;
  return m19SnapshotMutedForLoopback();
}

bool App::m19SnapshotMutedForLoopback() const {
  if (!kM19LoopbackEnabled) return false;
  if (last_loopback_rx_ms_ == 0) return false;
  return (millis() - last_loopback_rx_ms_) < kM19SnapshotMuteAfterRxMs;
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
  // Compact LoRa status — must fit kMaxLoraPacketBytes. Skip gu/mg on solicited replies.
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "v_st";
  doc["mid"] = String("vs") + String(millis() % 1000000);
  if (isIdentityAssigned()) doc["vid"] = vehicle_id_;
  doc["hid"] = identity_record_.hardware_uid;
  doc["ids"] = vehicleIdentityStateToString(identity_record_.identity_state);
  if (ack_mid && ack_mid[0]) doc["ack"] = ack_mid;
  doc["online"] = isTransmitterConnected();
  doc["up"] = millis();
  const FcMavlinkStatus& fc = fc_mavlink_.status();
  doc["fc"] = fc.connected;
  if (fc.connected) {
    if (fc.mav_sysid) doc["sysid"] = fc.mav_sysid;
    doc["mode"] = fc.custom_mode;
    doc["arm"] = fc.armed;
    if (fc.battery_voltage_v > 0.0f) doc["bat"] = fc.battery_voltage_v;
    else if (fc.battery_remaining_pct >= 0) doc["pct"] = fc.battery_remaining_pct;
  }
  if (rssi != 0) doc["rssi"] = rssi;
  if (snr != 0.0f) doc["snr"] = snr;
  // Unsolicited periodic status may include compact sensors if room; solicited keep lean.
  if (!(ack_mid && ack_mid[0]) && gps_uart_.status().enabled) {
    JsonObject gu = doc["gu"].to<JsonObject>();
    fillGpsCompactJson(gu, gps_uart_.status(), true);
  }
  if (sendJsonLine(doc, "v_st", false)) {
    logger_.info("snap", "VST_SENT");
  } else {
    logger_.warn("snap", "VST_OVERSIZE_OR_FAIL");
  }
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


bool App::sendLoopbackEchoOrReject(JsonDocument& out, const char* type_hint, const char* ack_mid,
                                   int32_t seq, const char* vehicle_hint) {
  ++loopback_rx_count_;
  last_loopback_seq_ = seq;
  last_loopback_rx_ms_ = millis();
  loopback_rx_started_ms_ = millis();
  (void)vehicle_hint;
  const unsigned long now = millis();
  if (last_echoed_seq_ == seq && seq != 0) {
    ++echo_retry_duplicate_rx_count_;
    last_loopback_reason_ = "duplicate_rx";
    return true;  // already echoed this seq
  }
  auto sendTinyReject = [&](const char* rsn) -> bool {
    JsonDocument rej;
    rej["v"] = 1;
    rej["t"] = type_hint ? type_hint : "lb_iecho";
    rej["mid"] = String("r") + String(now % 1000000);
    if (ack_mid && ack_mid[0]) rej["ack"] = ack_mid;
    rej["ok"] = 0;
    rej["hid"] = identity_record_.hardware_uid;
    JsonObject p = rej["p"].to<JsonObject>();
    if (seq != 0) p["seq"] = seq;
    p["rsn"] = rsn;
    return sendJsonLine(rej, type_hint ? type_hint : "lb_iecho", false);
  };
  if (last_loopback_echo_ms_ > 0 && (now - last_loopback_echo_ms_) < 60) {
    // Ping pongs are scheduled; do not rate-limit the schedule path for lb_pong.
    if (!(type_hint && strcmp(type_hint, kLoraLoopbackPong) == 0)) {
      ++loopback_reject_count_;
      last_loopback_reason_ = "rate_limited";
      if (!sendTinyReject("rl")) last_loopback_reason_ = "echo_send_failed";
      return false;
    }
  }
  if (seq != 0) {
    JsonObject p = out["p"].is<JsonObject>() ? out["p"].as<JsonObject>() : out["p"].to<JsonObject>();
    p["seq"] = seq;
  }
  // Slotting: schedule echo after reply delay so TX can enter RX-only window.
  String line;
  if (serializeJson(out, line) == 0) {
    ++echo_tx_fail_count_;
    return false;
  }
  pending_echo_line_ = line;
  pending_echo_type_ = type_hint ? type_hint : "lb_iecho";
  pending_echo_seq_ = seq;
  const bool is_ping_pong = (type_hint && strcmp(type_hint, kLoraLoopbackPong) == 0);
  const unsigned long reply_delay =
      is_ping_pong ? kM19PingReplyDelayFastMs : kM19EchoReplyDelayMs;
  const unsigned long reply_jitter =
      is_ping_pong ? kM19PingReplyJitterFastMs : kM19EchoReplyJitterMs;
  pending_echo_due_ms_ =
      now + reply_delay + static_cast<unsigned long>(random(reply_jitter + 1));
  pending_echo_active_ = true;
  ++echo_reply_delay_count_;
  last_loopback_reason_ = "echo_scheduled";
  return true;
}

void App::processPendingLoopbackEcho() {
  if (!pending_echo_active_) return;
  if (millis() < pending_echo_due_ms_) return;
  pending_echo_active_ = false;
  // R7: binary pong on air when runtime/compile binary air active.
  if (m19BinaryAirActive() && pending_echo_type_ == kLoraLoopbackPong) {
    JsonDocument out;
    if (deserializeJson(out, pending_echo_line_) == DeserializationError::Ok) {
      const uint16_t seq = static_cast<uint16_t>(out["p"]["seq"] | pending_echo_seq_ | 0);
      const uint8_t attempt = static_cast<uint8_t>(out["p"]["a"] | 0);
      uint16_t ack_tag = static_cast<uint16_t>(out["p"]["ack_tag"] | 0);
      if (ack_tag == 0) {
        const char* ack = out["ack"] | "";
        if (ack[0] == 'h') ack_tag = static_cast<uint16_t>(atoi(ack + 1));
        else ack_tag = m19HashTag16(ack);
      }
      uint8_t flags = kM19BinFlagPoFalse | kM19BinFlagEcho;
      if (attempt > 0) flags |= kM19BinFlagRetry;
      uint8_t buf[kM19BinPacketLen];
      m19PackBinPingPong(buf, sizeof(buf), kM19BinTypePong, seq, flags, attempt, ack_tag, 0,
                         static_cast<uint16_t>(millis() & 0xFFFF));
      if (lora_.sendBinary(buf, kM19BinPacketLen, kLoraLoopbackPong)) {
        last_echoed_seq_ = pending_echo_seq_;
        ++echo_reply_sent_count_;
        ++cmd_echo_sent_clear_busy_count_;
        last_loopback_echo_ms_ = millis();
        last_loopback_reason_ = "echoed_bin";
        logger_.info("lora", "echo_sent_binary_clear_busy");
        return;
      }
    }
  }
  if (!lora_.sendLine(pending_echo_line_, pending_echo_type_.c_str())) {
    // Fallback through LBT-aware path
    JsonDocument out;
    if (deserializeJson(out, pending_echo_line_) == DeserializationError::Ok) {
      if (!sendJsonLine(out, pending_echo_type_.c_str(), false)) {
        ++echo_tx_fail_count_;
        ++radio_tx_fail_count_;
        last_loopback_reason_ = "echo_send_failed";
        return;
      }
    } else {
      ++echo_tx_fail_count_;
      return;
    }
  } else {
    protocol_.onTx(pending_echo_type_.c_str(), pending_echo_line_.length());
  }
  const uint32_t delay_ms = static_cast<uint32_t>(millis() - loopback_rx_started_ms_);
  ++loopback_echo_immediate_count_;
  ++loopback_echo_sent_count_;
  ++radio_tx_echo_count_;
  ++p0_echo_sent_count_;
  ++echo_reply_sent_count_;
  ++cmd_echo_sent_clear_busy_count_;
  last_echoed_seq_ = pending_echo_seq_;
  loopback_echo_delay_sum_ms_ += delay_ms;
  ++loopback_echo_delay_samples_;
  if (loopback_echo_delay_samples_ == 1 || delay_ms < loopback_echo_delay_ms_min_) {
    loopback_echo_delay_ms_min_ = delay_ms;
  }
  if (delay_ms > loopback_echo_delay_ms_max_) loopback_echo_delay_ms_max_ = delay_ms;
  last_loopback_echo_ms_ = millis();
  last_loopback_reason_ = "echoed";
  logger_.info("lora", "echo_sent_clear_busy");
}

void App::handleLoopbackPing(JsonDocument& doc, const int rssi, const float snr) {
  // M19 R4: ultra-compact lb_pong — no vid/hid/text on air; TX expands to USB JSONL.
  (void)rssi;
  (void)snr;
  logger_.info("loopback", "control_loopback_ping");
  JsonObjectConst pin = doc["p"].as<JsonObjectConst>();
  const int32_t seq = pin.isNull() ? 0 : (pin["seq"] | 0);
  const int attempt = pin.isNull() ? 0 : (pin["a"] | pin["attempt"] | 0);
  JsonDocument out;
  out["v"] = 1;
  out["t"] = kLoraLoopbackPong;
  out["mid"] = String("p") + String(millis() % 1000000);
  out["ack"] = nsuAckMid(doc);
  out["ok"] = 1;
  // Ultra-compact: omit vid/hid on LoRa (TX expands after RX).
  JsonObject p = out["p"].to<JsonObject>();
  if (seq != 0) p["seq"] = seq;
  if (!pin.isNull()) {
    if (!pin["tr"].isNull()) p["tr"] = pin["tr"];
    else if (!pin["trace_id"].isNull()) p["tr"] = pin["trace_id"];
  }
  if (attempt > 0) p["a"] = attempt;
  p["po"] = 0;  // physical_output=false bit
  // R7: preserve binary ack_tag for compact pong packing / TX USB expand.
  {
    uint16_t ack_tag = 0;
    if (!pin.isNull()) ack_tag = static_cast<uint16_t>(pin["ack_tag"] | 0);
    if (ack_tag == 0) {
      const char* ack = nsuAckMid(doc);
      if (ack && ack[0] == 'h') ack_tag = static_cast<uint16_t>(atoi(ack + 1));
      else if (ack && ack[0]) ack_tag = m19HashTag16(ack);
    }
    if (ack_tag != 0) p["ack_tag"] = ack_tag;
  }
  sendLoopbackEchoOrReject(out, kLoraLoopbackPong, nsuAckMid(doc), seq, vehicle_id_.c_str());
}

void App::handleLoopbackIntentEcho(JsonDocument& doc, const int rssi, const float snr) {
  // M19: echo axes only; never applyLoraMcToFc_ / actuators.
  (void)rssi;
  (void)snr;
  logger_.info("loopback", "control_loopback_intent_echo");
  JsonObjectConst pin = doc["p"].as<JsonObjectConst>();
  const int32_t seq = pin.isNull() ? 0 : (pin["seq"] | 0);
  JsonDocument out;
  out["v"] = 1;
  out["t"] = kLoraLoopbackIntentAck;
  out["mid"] = String("i") + String(millis() % 1000000);
  out["ack"] = nsuAckMid(doc);
  out["ok"] = 1;
  if (isIdentityAssigned()) out["vid"] = vehicle_id_;
  out["hid"] = identity_record_.hardware_uid;
  JsonObject p = out["p"].to<JsonObject>();
  if (!pin.isNull()) {
    if (!pin["seq"].isNull()) p["seq"] = pin["seq"];
    if (!pin["trace_id"].isNull()) p["tr"] = pin["trace_id"];
    else if (!pin["tr"].isNull()) p["tr"] = pin["tr"];
    if (!pin["axis_primary"].isNull()) p["ap"] = pin["axis_primary"];
    else if (!pin["ap"].isNull()) p["ap"] = pin["ap"];
    if (!pin["axis_secondary"].isNull()) p["as"] = pin["axis_secondary"];
    else if (!pin["as"].isNull()) p["as"] = pin["as"];
  }
  sendLoopbackEchoOrReject(out, kLoraLoopbackIntentAck, nsuAckMid(doc), seq, vehicle_id_.c_str());
}

void App::handleLoopbackNeutralEcho(JsonDocument& doc, const int rssi, const float snr) {
  // M19: compact neutral echo; never drive actuators.
  (void)rssi;
  (void)snr;
  logger_.info("loopback", "control_neutral_echo");
  JsonObjectConst pin = doc["p"].as<JsonObjectConst>();
  const int32_t seq = pin.isNull() ? 0 : (pin["seq"] | 0);
  JsonDocument out;
  out["v"] = 1;
  out["t"] = kLoraLoopbackNeutralAck;
  out["mid"] = String("n") + String(millis() % 1000000);
  out["ack"] = nsuAckMid(doc);
  out["ok"] = 1;
  if (isIdentityAssigned()) out["vid"] = vehicle_id_;
  out["hid"] = identity_record_.hardware_uid;
  JsonObject p = out["p"].to<JsonObject>();
  p["n"] = 1;
  if (!pin.isNull()) {
    if (!pin["seq"].isNull()) p["seq"] = pin["seq"];
    if (!pin["trace_id"].isNull()) p["tr"] = pin["trace_id"];
    else if (!pin["tr"].isNull()) p["tr"] = pin["tr"];
  }
  // Neutral / E-STOP-like always attempts echo (priority path).
  last_loopback_echo_ms_ = 0;
  sendLoopbackEchoOrReject(out, kLoraLoopbackNeutralAck, nsuAckMid(doc), seq, vehicle_id_.c_str());
}

void App::handleLimitedBenchOutput(JsonDocument& doc, const int rssi, const float snr) {
  // M19.1: limited bench ACK path. Throttle always 0. Steering clamped to ±10%.
  // Does NOT call applyLoraMcToFc_ / raw PWM / RC override / arm.
  (void)rssi;
  (void)snr;
  if (!kM19LimitedPhysicalBenchEnabled) {
    JsonDocument rej;
    rej["v"] = 1;
    rej["t"] = kNsuBenchOutputAck;
    rej["ok"] = 0;
    rej["ack"] = nsuAckMid(doc);
    JsonObject p = rej["p"].to<JsonObject>();
    p["accepted"] = false;
    p["applied"] = false;
    p["limited"] = true;
    p["physical_output"] = "limited_bench";
    p["reason"] = "bench_disabled";
    p["throttle_percent"] = 0;
    p["steering_percent"] = 0;
    sendJsonLine(rej, kNsuBenchOutputAck, false);
    return;
  }

  const char* type = protocolGetType(doc);
  JsonObjectConst pin = doc["p"].as<JsonObjectConst>();
  float steer = 0.0f;
  if (!pin.isNull()) {
    if (!pin["steering_percent"].isNull()) steer = pin["steering_percent"] | 0.0f;
    else if (!pin["s"].isNull()) steer = pin["s"] | 0.0f;
  }
  if (steer > kM19BenchMaxSteeringPercent) steer = kM19BenchMaxSteeringPercent;
  if (steer < -kM19BenchMaxSteeringPercent) steer = -kM19BenchMaxSteeringPercent;

  if (type && strcmp(type, kNsuBenchOutputEnable) == 0) {
    limited_bench_active_ = true;
    limited_bench_steering_pct_ = 0.0f;
    steer = 0.0f;
  } else if (type && strcmp(type, kNsuBenchOutputDisable) == 0) {
    limited_bench_active_ = false;
    limited_bench_steering_pct_ = 0.0f;
    steer = 0.0f;
  } else if (type && strcmp(type, kNsuBenchNeutral) == 0) {
    limited_bench_steering_pct_ = 0.0f;
    steer = 0.0f;
  } else if (type && strcmp(type, kNsuBenchSteeringTest) == 0) {
    if (!limited_bench_active_) {
      JsonDocument rej;
      rej["v"] = 1;
      rej["t"] = kNsuBenchOutputAck;
      rej["ok"] = 0;
      rej["ack"] = nsuAckMid(doc);
      JsonObject p = rej["p"].to<JsonObject>();
      p["accepted"] = false;
      p["applied"] = false;
      p["limited"] = true;
      p["physical_output"] = "limited_bench";
      p["reason"] = "bench_not_enabled";
      p["throttle_percent"] = 0;
      p["steering_percent"] = 0;
      sendJsonLine(rej, kNsuBenchOutputAck, false);
      return;
    }
    limited_bench_steering_pct_ = steer;
  }

  // Soft apply: store commanded percent only (no raw PWM / motor path on this stage).
  // Physical micro-deflection may be added later via BenchActuatorTest with confirm.

  JsonDocument out;
  out["v"] = 1;
  out["t"] = kNsuBenchOutputAck;
  out["mid"] = String("boa") + String(millis() % 1000000);
  out["ack"] = nsuAckMid(doc);
  out["ok"] = 1;
  if (isIdentityAssigned()) out["vid"] = vehicle_id_;
  JsonObject p = out["p"].to<JsonObject>();
  p["kind"] = kNsuBenchOutputAck;
  p["accepted"] = true;
  p["applied"] = true;
  p["limited"] = true;
  p["physical_output"] = "limited_bench";
  p["enabled"] = limited_bench_active_;
  p["steering_percent"] = limited_bench_steering_pct_;
  p["throttle_percent"] = 0;
  if (!pin.isNull() && !pin["seq"].isNull()) p["seq"] = pin["seq"];
  sendJsonLine(out, kNsuBenchOutputAck, false);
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

  // M18: operator_confirmed required; force/override forbidden.
  const bool operator_confirmed =
      (doc["oc"] | 0) != 0 || (p["operator_confirmed"] | false);
  if (!operator_confirmed) {
    sendVehicleIdentityAck(mid, false, "operator_confirmation_required");
    return;
  }
  const bool override_requested =
      (doc["ovr"] | 0) != 0 || (p["operator_override"] | false) || (p["force"] | false);
  if (override_requested) {
    sendVehicleIdentityAck(mid, false, "force_forbidden_m18");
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

  if (isIdentityAssigned()) {
    sendVehicleIdentityAck(mid, false, "already_assigned");
    return;
  }

  if (identity_record_.identity_state == VehicleIdentityState::kLocked) {
    sendVehicleIdentityAck(mid, false, "provisioning_disabled");
    return;
  }

  // Identity-only: write ARGO vehicle_id; do NOT rewrite MAVLink SYSID.
  vehicle_id_ = new_vid;
  vehicleIdentityVehicleIdToNodeId(new_vid, identity_record_.node_id,
                                   sizeof(identity_record_.node_id));
  node_id_ = identity_record_.node_id;
  const char* dname = doc["dn"] | p["display_name"] | "";
  if (dname[0]) {
    strlcpy(identity_record_.display_name, dname, sizeof(identity_record_.display_name));
    vehicle_name_ = dname;
  }
  const char* vtype = p["vehicle_type"] | p["platform_type"] | "";
  if (vtype[0]) strlcpy(identity_record_.vehicle_type, vtype, sizeof(identity_record_.vehicle_type));
  const char* assigned_by = p["assigned_by"] | "ARGO_NSU";
  strlcpy(identity_record_.assigned_by, assigned_by, sizeof(identity_record_.assigned_by));
  if (mid && mid[0]) strlcpy(identity_record_.assignment_mid, mid, sizeof(identity_record_.assignment_mid));
  identity_record_.identity_state = VehicleIdentityState::kAssigned;
  identity_record_.assigned_at_ms = millis();
  identity_record_.passport_schema_version = 2;

  if (!saveVehicleIdentity("")) {
    sendVehicleIdentityAck(mid, false, "storage_error");
    return;
  }

  sendVehicleIdentityAck(mid, true, nullptr);
  logger_.info("identity", ("assigned " + vehicle_id_).c_str());
  sendPassportSnapshot(mid);  // updated passport with assigned ID
}

void App::maybeSendIdentityUnknown() {
  if (isIdentityAssigned() || !isTransmitterConnected()) return;
  const unsigned long now = millis();
  if (last_identity_unknown_ms_ > 0 && (now - last_identity_unknown_ms_) < kIdentityUnknownIntervalMs) {
    return;
  }
  sendDeviceIdentityUnknown();
}

void App::loadPassportConfig() {
  passport_config_ = CmdPassportConfig{};
  if (!passport_config_storage_.load(passport_config_)) {
    passport_config_loaded_ = false;
    logger_.warn("passport", passport_config_.warning[0] ? passport_config_.warning
                                                         : "passport_config_defaults");
    return;
  }
  passport_config_loaded_ = true;
  logger_.info("passport", "passport_config_loaded");
}

void App::maybeAutoSendPassport() {
  if (!isTransmitterConnected()) return;
  const unsigned long now = millis();
  if (last_auto_passport_ms_ > 0 && (now - last_auto_passport_ms_) < kAutoPassportMinIntervalMs) {
    return;
  }
  // First contact after link up: auto-send passport once.
  if (last_auto_passport_ms_ == 0) {
    sendPassportSnapshot(nullptr);
  }
}

void App::getPassportConfigJson(JsonDocument& doc) const {
  passportConfigToJson(passport_config_, doc.to<JsonObject>());
  doc["loaded"] = passport_config_loaded_;
}

bool App::setPassportConfigFromJson(JsonDocument& body, String& error) {
  error = "";
  CmdPassportConfig next{};
  if (!passportConfigFromJson(body.as<JsonObjectConst>(), next)) {
    error = "invalid_passport_config";
    return false;
  }
  if (!passport_config_storage_.save(next)) {
    error = "storage_error";
    return false;
  }
  passport_config_ = next;
  passport_config_loaded_ = true;
  // Auto-resend passport after Web UI settings change.
  sendPassportSnapshot(nullptr);
  return true;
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
