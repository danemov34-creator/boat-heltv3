#include "app.h"

#include <WiFi.h>
#include <cmath>
#include <cstring>

#include "hardware_config.h"
#include "m19_binary_ping.h"
#include "m19_loopback.h"
#include "protocol_constants.h"
#include "protocol_types.h"
#include "pult_input_status.h"
#include "usb_hid_host_driver.h"
#include "usb_hid_pult_config.h"
#include "usb_hid_pult_input.h"
#include "web_server.h"

#include "pult_feature.h"
#include "link_stub_driver.h"
#include "link_types.h"

namespace {
App* g_app = nullptr;
WebServerManager g_web;

void onButtonShort() {
  if (g_app) g_app->cycleDisplayPage();
}

void onButtonLong() {
  if (!g_app) return;
  if (g_app->isAccessPointActive()) {
    g_app->stopAccessPoint();
    g_app->logger().operatorAction("button", "AP stopped");
  } else {
    g_app->startAccessPoint();
    g_app->logger().operatorAction("button", "AP started");
  }
}

void onButtonSafe() {
  if (!g_app) return;
  g_app->activateSafeMode();
  if (!g_app->isAccessPointActive()) g_app->startAccessPoint();
}

int clampControl(int v) {
  if (v < -1000) return -1000;
  if (v > 1000) return 1000;
  return v;
}
}  // namespace

ModeSwitchContext App::buildModeContext() const {
  ModeSwitchContext ctx;
  ctx.safe_mode = safe_mode_;
  ctx.range_test_active = range_test_.running;
  ctx.bound = bound_;
  ctx.pult_connected = pult_.isConnected();
  ctx.selected_vehicle_online =
      selected_vehicle_id_.length() > 0 && isVehicleOnline(selected_vehicle_id_);
  ctx.manual_control_enabled = manual_enabled_;
  ctx.selected_vehicle_id = selected_vehicle_id_.c_str();
  return ctx;
}

BindState App::computeBindState() const { return bind_runtime_state_; }

bool App::isBindActive() const {
  return bind_runtime_state_ == BindState::BOUND ||
         bind_runtime_state_ == BindState::RESTORED_BOUND;
}

bool App::bindRequirementMet() const {
  if (isBindActive()) return true;
  if (kAllowUnboundDirectSingleMock && !persisted_bind_) return true;
  return false;
}

ControlOwner App::computeControlOwner() const {
  if (safe_mode_ || range_test_.running) return ControlOwner::NONE;
  if (mode_.operationMode() == OperationMode::GATEWAY_NSU && gatewayEnabled())
    return ControlOwner::NSU_ARGO;
  if (mode_.operationMode() == OperationMode::DIRECT_SINGLE && directSingleEnabled() &&
      manual_enabled_)
    return ControlOwner::LOCAL_PULT;
  return ControlOwner::NONE;
}

bool App::gatewayEnabled() const {
  if (safe_mode_ || range_test_.running) return false;
  return mode_.operationMode() == OperationMode::GATEWAY_NSU;
}

bool App::directSingleEnabled() const {
  if (safe_mode_ || range_test_.running) return false;
  return mode_.operationMode() == OperationMode::DIRECT_SINGLE;
}

bool App::nsuControlAllowed() const {
  return gatewayEnabled() && !safe_mode_ && !range_test_.running &&
         mode_.operationMode() == OperationMode::GATEWAY_NSU;
}

bool App::directPultControlAllowed() const {
  return directSingleEnabled() && bindRequirementMet() && selected_vehicle_id_.length() > 0 &&
         isVehicleOnline(selected_vehicle_id_) && pult_.isConnected() && !safe_mode_ &&
         !range_test_.running;
}

String App::controlTargetVehicleId() const {
  if (bound_) return bound_vehicle_id_;
  if (selected_vehicle_id_.length() > 0) return selected_vehicle_id_;
  return "";
}

bool App::manualControlAllowed() const {
  return directPultControlAllowed() && manual_enabled_;
}

String App::currentBlockReason() const {
  if (safe_mode_) return "safe_mode";
  if (range_test_.running) return "range_test_active";
  if (mode_.operationMode() == OperationMode::DIRECT_SINGLE) {
    if (selected_vehicle_id_.length() == 0) return "no_selected_vehicle";
    if (!isVehicleOnline(selected_vehicle_id_) &&
        bind_runtime_state_ != BindState::STALE &&
        bind_runtime_state_ != BindState::LOST)
      return "selected_vehicle_offline";
    if (bind_runtime_state_ == BindState::STALE) return "waiting_vehicle_heartbeat";
    if (bind_runtime_state_ == BindState::LOST) return "vehicle_lost";
    if (bind_runtime_state_ == BindState::FAILED && bind_last_error_.length() > 0)
      return bind_last_error_;
    if (!bindRequirementMet()) return "bind_required";
    if (kPultDetectionPhaseOnly) return "detection_phase_only";
    if (!pult_.isConnected()) return "pult_not_connected";
    if (!pult_.hasFreshInput(millis())) return "pult_input_stale";
  }
  const String mode_block = mode_.blockReason();
  if (mode_block.length() > 0) return mode_block;
  return "";
}

void App::refreshModeBlockReason() {
  if (safe_mode_) {
    mode_.setBlockReason("safe_mode");
    return;
  }
  if (range_test_.running) {
    mode_.setBlockReason("range_test_active");
    return;
  }
  if (mode_.operationMode() == OperationMode::DIRECT_SINGLE) {
    if (selected_vehicle_id_.length() == 0)
      mode_.setBlockReason("no_selected_vehicle");
    else if (bind_runtime_state_ == BindState::STALE)
      mode_.setBlockReason("waiting_vehicle_heartbeat");
    else if (bind_runtime_state_ == BindState::LOST)
      mode_.setBlockReason("vehicle_lost");
    else if (bind_runtime_state_ == BindState::FAILED)
      mode_.setBlockReason(bind_last_error_.length() > 0 ? bind_last_error_.c_str()
                                                         : "bind_failed");
    else if (!isVehicleOnline(selected_vehicle_id_) && !isBindActive())
      mode_.setBlockReason("selected_vehicle_offline");
    else if (!bindRequirementMet())
      mode_.setBlockReason("bind_required");
    else if (kPultDetectionPhaseOnly)
      mode_.setBlockReason("detection_phase_only");
    else if (!pult_.isConnected())
      mode_.setBlockReason("pult_not_connected");
    else
      mode_.setBlockReason("");
    return;
  }
  mode_.setBlockReason("");
}

void App::syncDerivedFlags() {
  if (persisted_bind_ && bound_vehicle_id_.length() > 0) {
    const bool online = isVehicleOnline(bound_vehicle_id_);
    if (!online && (bind_runtime_state_ == BindState::BOUND ||
                    bind_runtime_state_ == BindState::RESTORED_BOUND)) {
      bind_runtime_state_ = BindState::LOST;
      bind_last_error_ = "vehicle_lost";
    }
  }
  refreshModeBlockReason();
  if (!manualControlAllowed()) manual_enabled_ = false;
}

void App::init() {
  g_app = this;
  boot_ms_ = millis();
  pinMode(kVextPin, OUTPUT);
  digitalWrite(kVextPin, LOW);
  Serial.begin(kUsbBaud);
  delay(100);
  logger_.begin();
  usbHostEventLogInit(&logger_);
  logger_.info("boot", kDeviceName);
  display_.begin(kOledSdaPin, kOledSclPin, kOledRstPin, kVextPin);
  display_.showBoot(kRole, "LoRa init...");
  indicators_.begin(&display_, kExternalLedSystemPin, kExternalLedLinkPin, kUseExternalLeds,
                    kLedActiveHigh);
  indicators_.setState(IndicatorState::kBooting, true);
  if (!lora_.begin(&logger_)) {
    display_.showBoot(kRole, "LoRa FAIL");
    indicators_.setState(IndicatorState::kLinkError, true);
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
  mode_.setOperationMode(OperationMode::GATEWAY_NSU);
  pult_.begin();
  loadPersistentBind();
  initLinkManager();
  initNsuGateway();
  announceNsuGatewayBoot();
  display_.showBoot(kRole, "Ready");
  indicators_.setState(IndicatorState::kBooting, false);
  indicators_.setState(IndicatorState::kRunning, true);
  logger_.info("boot", "Ready — GATEWAY_NSU default");
  if (kAutoStartWebApOnBoot) {
    if (!startAccessPoint()) {
      display_.showBoot(kRole, "AP FAIL — btn 3s");
      logger_.error("wifi", "AP auto-start failed");
    }
  }
}

void App::update() {
  button_.update();
  lora_.update();
  indicators_.updateBlink(millis());
  processAckTimeouts();
  // M19: loopback must not be starved by tx_hb / generic queue under kMinLoraTxIntervalMs.
  processLoopbackTxQueue();
  processTxQueue();
  syncDerivedFlags();
  pult_.update(millis());
  if (strcmp(pult_.activeDriverName(), "usb_hid") == 0 && manual_enabled_) {
    const bool connected = pult_.isConnected();
    if (pult_was_connected_ && !connected) {
      manual_enabled_ = false;
      last_manual_control_block_reason_ = "pult_input_lost";
      pult_.noteTimeout();
      if (kPultControlRuntimeEnabled) {
        String stop_err;
        sendStopControl("pult_input_lost", stop_err);
      }
    }
    pult_was_connected_ = connected;
  } else {
    pult_was_connected_ = pult_.isConnected();
  }
  processDirectSingleAutoSend();
  if (kUsbSerialNsuEnabled) {
    nsu_uplink_.update();
    processNsuPendingPingTimeouts();
    processNsuPingRetries();
    processNsuUsbHeartbeat();
  }
  link_manager_.update(millis());

  static unsigned long last_hb = 0;
  // After loopback on-air, keep RX free so Commander echo can return (half-duplex R3).
  const bool post_lb_quiet = m19InEchoWaitWindow();
  if (post_lb_quiet) {
    ++loopback_mute_window_count_;
    if ((millis() - last_loopback_air_ms_) < kM19EchoWaitWindowMs) {
      ++loopback_echo_wait_window_count_;
    }
  } else if (last_loopback_air_ms_ > 0) {
    // Mute window just expired without echo clear.
    ++tx_mute_expired_count_;
    ++echo_rx_window_timeout_count_;
    last_loopback_air_ms_ = 0;
  }
  const unsigned long hb_interval =
      quiet_mode_active_
          ? kM19VehHbDuringSoakMs
          : (kM19LoopbackEnabled ? kM19TxDiagnosticKeepaliveMs : kTxHeartbeatIntervalMs);
  if (!post_lb_quiet && millis() - last_hb >= hb_interval &&
      (mode_.operationMode() == OperationMode::GATEWAY_NSU ||
       mode_.operationMode() == OperationMode::DIRECT_SINGLE)) {
    last_hb = millis();
    sendTxHeartbeat();
  } else if (post_lb_quiet && millis() - last_hb >= hb_interval) {
    ++p3_deferred_count_;
  }

  if (range_test_.running) {
    static unsigned long last_rng = 0;
    if (millis() - last_rng >= kRangeTestIntervalMs) {
      last_rng = millis();
      sendRangePacket();
    }
  }

  protocol_.checkPingTimeout(millis());
  const LinkPresenceState radio_presence =
      computeLinkPresence(protocol_.last_seen_ms, millis());
  const bool link_ok = linkPresenceIsConnected(radio_presence);
  protocol_.setConnected(link_ok);
  protocol_.updateLinkHealth(millis());
  fleet_online_ = link_ok;
  nsu_connected_prev_ = nsu_connected_;
  maybeEmitLinkQualitySnapshot();
  nsu_connected_ = nsu_uplink_.connectedHint();
  processLocalJoystickFailoverWatchdog();
  updateFailsafe();
  updateLinkHistorySample();
  updateIndicators();
  updateDisplay();

  if (ap_active_) {
    g_web.loop();
    if (ap_auto_stop_timeout_ms_ > 0 && getAccessPointAutoStopRemainingMs() == 0) {
      logger_.info("wifi", "AP auto-stop");
      stopAccessPoint();
    }
  }
}

String App::buildApSsid() const {
  const uint64_t mac = ESP.getEfuseMac();
  char buffer[32];
  snprintf(buffer, sizeof(buffer), "%s_%04X", kApSsidPrefix, static_cast<uint16_t>(mac & 0xFFFF));
  return String(buffer);
}

bool App::startAccessPoint() {
  if (ap_active_) return true;
  ap_active_ = true;
  WiFi.setSleep(false);
  WiFi.mode(WIFI_AP);
  const String ssid = buildApSsid();
  if (!WiFi.softAP(ssid.c_str(), kDefaultApPassword, 1, 0, 4)) {
    ap_active_ = false;
    WiFi.mode(WIFI_MODE_NULL);
    logger_.error("wifi", "softAP failed");
    return false;
  }
  ap_started_ms_ = millis();
  if (!g_web.begin(this)) {
    logger_.error("web", "web server begin failed");
    stopAccessPoint();
    return false;
  }
  indicators_.setState(IndicatorState::kApEnabled, true);
  logger_.info("wifi", ("AP " + ssid).c_str());
  display_.showBoot(kRole, ap_active_ ? "AP ON" : "Ready");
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
  manual_enabled_ = false;
  stopRangeTest();
  mode_.setBlockReason("safe_mode");
  indicators_.setState(IndicatorState::kSafeMode, true);
  logger_.warn("system", "Safe mode overlay active");
}

bool App::clearSafeMode() {
  if (!safe_mode_) return true;
  safe_mode_ = false;
  indicators_.setState(IndicatorState::kSafeMode, false);
  refreshModeBlockReason();
  logger_.info("system", "Safe mode cleared — control requires explicit enable");
  return true;
}

bool App::setOperationMode(const char* mode_name, String& error_out) {
  const OperationMode target = operationModeFromString(mode_name);
  const ModeSwitchContext ctx = buildModeContext();

  if (target == OperationMode::GATEWAY_NSU) {
    if (manual_enabled_) {
      disableManualControl();
      String stop_err;
      sendStopControl("mode_change", stop_err);
    }
    if (range_test_.running) stopRangeTest();
    if (!mode_.trySetGatewayNsu(ctx, error_out)) return false;
    applyGatewayNsuSideEffects();
    logger_.info("mode", "GATEWAY_NSU");
    return true;
  }

  if (target == OperationMode::DIRECT_SINGLE) {
    if (pultFeatureFrozen() || !kDirectSingleControlEnabled) {
      error_out = "pult_feature_frozen";
      return false;
    }
    if (range_test_.running) stopRangeTest();
    if (!mode_.trySetDirectSingle(ctx, error_out)) return false;
    applyDirectSingleSideEffects();
    logger_.info("mode", "DIRECT_SINGLE");
    return true;
  }

  error_out = "unknown mode";
  return false;
}

void App::applyGatewayNsuSideEffects() {
  manual_enabled_ = false;
  refreshModeBlockReason();
}

void App::applyDirectSingleSideEffects() {
  manual_enabled_ = false;
  refreshModeBlockReason();
}

bool App::selectPultDriver(const char* driver, String& error_out) {
  if (pultFeatureFrozen()) {
    error_out = "pult_feature_frozen";
    return false;
  }
  if (!pult_.selectDriver(driver, error_out)) return false;
  pult_was_connected_ = pult_.isConnected();
  refreshModeBlockReason();
  logger_.info("pult", driver);
  return true;
}

const char* App::pultDriverLastError(const char* driver) const {
  return pult_.driverLastError(driver);
}

bool App::setPultVirtualInput(const int throttle, const int steering, const int aux1,
                               const int aux2) {
  if (pultFeatureFrozen()) return false;
  pult_.setVirtualInput(throttle, steering, aux1, aux2, millis());
  refreshModeBlockReason();
  return true;
}

bool App::enableDirectSingleControl(const bool confirmed, String& error_out) {
  if (pultFeatureFrozen()) {
    error_out = "pult_feature_frozen";
    return false;
  }
  if (!confirmed) {
    error_out = "confirmation required";
    return false;
  }
  return enableManualControl(error_out);
}

void App::disableDirectSingleControl() { disableManualControl(); }

bool App::directSingleStop(String& error_out) {
  if (pultFeatureFrozen()) {
    error_out = "pult_feature_frozen";
    return false;
  }
  return sendStopControl("operator", error_out);
}

void App::processDirectSingleAutoSend() {
  if (!kPultControlRuntimeEnabled) return;
  if (!manual_enabled_ || mode_.operationMode() != OperationMode::DIRECT_SINGLE) return;
  const unsigned long now = millis();
  if (now - last_manual_send_ms_ < kManualControlMinIntervalMs) return;
  if (!pult_.hasFreshInput(now)) {
    ++manual_control_blocked_count_;
    last_manual_control_block_reason_ = "pult_input_stale";
    pult_.noteTimeout();
    return;
  }
  String err;
  if (!sendManualControlInternal(pult_.throttle(), pult_.steering(), err, true)) {
    if (err.length() > 0) last_manual_control_block_reason_ = err;
    if (err == "pult_input_stale" || err == "rate limited") ++manual_control_blocked_count_;
  }
}

bool App::selectVehicle(const String& vehicle_id, String& error_out) {
  if (!findFleetEntry(vehicle_id)) {
    error_out = "vehicle not in fleet registry";
    return false;
  }
  selected_vehicle_id_ = vehicle_id;
  logger_.info("fleet", ("selected " + vehicle_id).c_str());
  refreshModeBlockReason();
  return true;
}

void App::getPultStatusJson(JsonDocument& doc) const {
  pult_.getStatusJson(doc, millis());
  if (pultFeatureFrozen()) appendPultFrozenDoc(doc);
}

void App::getPultInputStatusJson(JsonDocument& doc) const {
  const unsigned long now = millis();
  const PultInputStatus st = pult_.getInputStatus(now);
  char vid_buf[8] = "";
  char pid_buf[8] = "";
  if (st.device_vid) snprintf(vid_buf, sizeof(vid_buf), "%04x", st.device_vid);
  if (st.device_pid) snprintf(pid_buf, sizeof(pid_buf), "%04x", st.device_pid);
  doc["connected"] = st.connected;
  doc["interface"] = st.interface_name;
  doc["driver"] = st.driver;
  doc["active_driver"] = st.active_driver;
  doc["available"] = st.available;
  doc["report_count"] = st.report_count;
  doc["source"] = st.source;
  doc["last_seen_ms"] = st.last_seen_ms;
  doc["last_report_ms"] = st.last_report_ms;
  doc["input_age_ms"] = st.input_age_ms;
  doc["last_report_size"] = st.last_report_size;
  doc["axis_count"] = st.axis_count;
  doc["button_count"] = st.button_count;
  doc["hat_count"] = st.hat_count;
  doc["device_vid"] = vid_buf;
  doc["device_pid"] = pid_buf;
  doc["manufacturer"] = st.manufacturer ? st.manufacturer : "";
  doc["product"] = st.product ? st.product : "";
  doc["host_power"] = st.host_power ? st.host_power : "unknown";
  if (st.vbus_known) {
    doc["vbus_present"] = st.vbus_present;
  } else {
    doc["vbus_present"] = nullptr;
  }
  doc["last_error"] = st.last_error ? st.last_error : "";
  doc["raw_supported"] = st.raw_supported;
  doc["control_allowed"] = false;
  doc["control_runtime_enabled"] = kPultControlRuntimeEnabled;
  doc["detection_phase_only"] = kPultDetectionPhaseOnly;
  doc["control_block_reason"] = st.control_block_reason;
  doc["block_reason"] = st.block_reason;
  doc["pult_connected"] = pult_.isConnected();
  doc["fresh"] = pult_.hasFreshInput(now);
  doc["usb_hid_compiled"] = usbHidPultCompiled();
  doc["usb_hid_available"] = pult_.isDriverAvailable("usb_hid");
  doc["usb_host_enabled"] = usbHidPultInputInstance().usbHostEnabled();
  doc["usb_host_available"] = usbHidPultCompiled() && pult_.isDriverAvailable("usb_hid");
  doc["build_env"] = usbHidBackendEnvName();
  doc["firmware_env"] = usbHidBackendEnvName();
  doc["default_driver_usb_hid"] = defaultPultDriverUsbHid();
  JsonObject drivers_meta = doc["drivers"].to<JsonObject>();
  drivers_meta["web_virtual"] = pult_.isDriverAvailable("web_virtual");
  drivers_meta["usb_hid"] = pult_.isDriverAvailable("usb_hid");
  drivers_meta["serial_crsf_ppm"] = pult_.isDriverAvailable("serial_crsf_ppm");
  if (mode_.operationMode() == OperationMode::DIRECT_SINGLE) {
    doc["mode_block_reason"] = currentBlockReason().length() > 0 ? currentBlockReason() : "";
  } else {
    doc["mode_block_reason"] = "not_in_direct_single";
  }
  if (pultFeatureFrozen()) appendPultFrozenDoc(doc);
}

void App::resetPultReportCount() {
  if (pultFeatureFrozen()) return;
  pult_.resetReportCount();
}

void App::getUsbHostStatusJson(JsonDocument& doc) const {
  usbHidHostDriverInstance().fillHostStatusJson(doc);
  if (pultFeatureFrozen()) appendPultFrozenDoc(doc);
}

void App::resetUsbHostStats() {
  if (pultFeatureFrozen()) return;
  pult_.resetReportCount();
  usbHidHostDriverInstance().resetHostStats();
}

void App::getPultHidMappingJson(JsonDocument& doc) const { pult_.getHidMappingJson(doc); }

bool App::setPultHidMapping(const JsonObject& obj, String& error_out) {
  if (pultFeatureFrozen()) {
    error_out = "pult_feature_frozen";
    return false;
  }
  if (!pult_.setHidMapping(obj, error_out)) return false;
  return true;
}

void App::resetPultHidMapping() {
  if (pultFeatureFrozen()) return;
  pult_.resetHidMapping();
}

void App::calibratePultHidNeutral() {
  if (pultFeatureFrozen()) return;
  pult_.calibrateHidNeutral();
}

void App::getDirectSingleJson(JsonDocument& doc) const {
  const unsigned long now = millis();
  doc["operation_mode"] = operationModeToString(mode_.operationMode());
  doc["enabled"] = mode_.operationMode() == OperationMode::DIRECT_SINGLE;
  doc["selected_vehicle_id"] = selected_vehicle_id_;
  doc["selected_vehicle_online"] =
      selected_vehicle_id_.length() > 0 && isVehicleOnline(selected_vehicle_id_);
  doc["bind_state"] = bindStateToString(computeBindState());
  doc["bind_bypassed_for_bench"] = kAllowUnboundDirectSingleMock && !bound_;
  doc["pult_connected"] = pult_.isConnected();
  doc["pult_fresh"] = pult_.hasFreshInput(now);
  doc["active_driver"] = pult_.activeDriverName();
  doc["manual_control_enabled"] = manual_enabled_;
  doc["manual_control_allowed"] =
      kPultControlRuntimeEnabled && directPultControlAllowed() && pult_.hasFreshInput(now);
  doc["control_runtime_enabled"] = kPultControlRuntimeEnabled;
  doc["detection_phase_only"] = kPultDetectionPhaseOnly;
  const String block = manualControlBlockReason();
  doc["block_reason"] = block.length() > 0 ? block : "";
  doc["send_rate_hz"] = kManualControlSendRateHz;
  doc["last_sent_ms"] = last_manual_send_ms_;
  doc["sent_count"] = manual_sent_count_;
  doc["dropped_count"] = manual_dropped_count_;
  doc["mock_only"] = true;
  appendControlDiagnostics(doc);
  if (pultFeatureFrozen()) appendPultFrozenDoc(doc);
}

void App::appendControlDiagnostics(JsonDocument& doc) const {
  doc["pult_input_count"] = pult_.inputCount();
  doc["pult_timeout_count"] = pult_.timeoutCount();
  doc["manual_control_sent_count"] = manual_sent_count_;
  doc["manual_control_dropped_count"] = manual_dropped_count_;
  doc["manual_control_blocked_count"] = manual_control_blocked_count_;
  doc["stop_sent_count"] = stop_sent_count_;
  doc["last_manual_control_block_reason"] = last_manual_control_block_reason_;
}

MsgPriority App::priorityForType(const char* type) const {
  if (!type) return MsgPriority::PRIORITY_NORMAL;
  if (strcmp(type, "stop") == 0) return MsgPriority::PRIORITY_CRITICAL;
  if (strcmp(type, "lb_neut") == 0 || strcmp(type, kLoraLoopbackNeutral) == 0)
    return MsgPriority::PRIORITY_CRITICAL;
  if (strcmp(type, "lb_ping") == 0 || strcmp(type, "lb_intent") == 0 ||
      strcmp(type, kLoraLoopbackPing) == 0 || strcmp(type, kLoraLoopbackIntent) == 0)
    return MsgPriority::PRIORITY_HIGH;
  if (strcmp(type, "mc") == 0 || strcmp(type, "ping") == 0 || strcmp(type, "ack") == 0)
    return MsgPriority::PRIORITY_HIGH;
  // P2 solicited status / P3 heartbeats — lower than loopback so mute windows work.
  if (strcmp(type, "v_st") == 0 || strcmp(type, "cst") == 0) return MsgPriority::PRIORITY_NORMAL;
  if (strcmp(type, "tx_hb") == 0 || strcmp(type, "veh_hb") == 0) return MsgPriority::PRIORITY_NORMAL;
  if (strcmp(type, "raw") == 0 || strcmp(type, "rng") == 0 || strcmp(type, "ng") == 0 ||
      strcmp(type, "ni") == 0 || strcmp(type, "nav_snap") == 0 ||
      strcmp(type, "fc_snap") == 0 || strcmp(type, "peri_snap") == 0)
    return MsgPriority::PRIORITY_LOW;
  return MsgPriority::PRIORITY_NORMAL;
}

bool App::m19InEchoWaitWindow() const {
  if (!kM19LoopbackEnabled || last_loopback_air_ms_ == 0) return false;
  // Echo RX mute uses calibrated ping window; quiet light/full differ only in
  // snapshot/hb policy — do NOT shorten mute around ping (hurts pong).
  const unsigned long quiet_ms =
      last_loopback_was_ping_ ? kM19PingPostLoopbackQuietMs : kM19PostLoopbackQuietMs;
  return (millis() - last_loopback_air_ms_) < quiet_ms;
}

bool App::m19ShouldDeferNonUrgentTx(const MsgPriority priority, const char* type_hint) const {
  if (!m19InEchoWaitWindow()) return false;
  if (priority == MsgPriority::PRIORITY_CRITICAL) return false;
  if (isLoopbackLoraType(type_hint)) return false;
  // Never defer P0/P1 loopback pong path.
  if (priority == MsgPriority::PRIORITY_HIGH) return false;
  return true;
}

void App::m19ClearMuteOnEchoRx(const int32_t seq) {
  if (last_loopback_air_ms_ != 0) {
    ++echo_rx_clear_mute_count_;
    ++tx_mute_cleared_by_echo_count_;
    logger_.info("lora", "echo_rx_clear_mute");
    if (last_loopback_was_ping_) {
      logger_.info("lora", "ping_echo_rx_clear_window");
    }
  }
  last_loopback_air_ms_ = 0;
  last_loopback_was_ping_ = false;
  loopback_pending_seq_ = 0;
  loopback_pending_since_ms_ = 0;
  last_echo_seq_cleared_ = seq;
  ++echo_rx_window_success_count_;
}

void App::m19SetQuietMode(const bool active, const uint8_t level) {
  const uint8_t next_level = active ? level : kM19QuietOff;
  if (active == quiet_mode_active_ && next_level == quiet_mode_level_) return;
  quiet_mode_active_ = active;
  quiet_mode_level_ = next_level;
  if (active) {
    ++quiet_mode_enter_count_;
    if (quiet_mode_level_ == kM19QuietMinimal) logger_.info("m19", "quiet_mode_enter_minimal");
    else if (quiet_mode_level_ == kM19QuietLight) logger_.info("m19", "quiet_mode_enter_light");
    else logger_.info("m19", "quiet_mode_enter");
  } else {
    ++quiet_mode_exit_count_;
    logger_.info("m19", "quiet_mode_exit");
  }
}

void App::m19RememberPingAckTag(const uint16_t ack_tag, const char* nsu_mid, const uint16_t seq) {
  ping_ack_tags_[ping_ack_map_idx_] = ack_tag;
  ping_ack_seqs_[ping_ack_map_idx_] = seq;
  ping_ack_mids_[ping_ack_map_idx_] = nsu_mid ? nsu_mid : "";
  ping_ack_map_idx_ = (ping_ack_map_idx_ + 1) % kM19PingTagMap;
}

const char* App::m19LookupPingAckTag(const uint16_t ack_tag) const {
  for (size_t i = 0; i < kM19PingTagMap; ++i) {
    if (ping_ack_tags_[i] == ack_tag && ping_ack_mids_[i].length() > 0) {
      return ping_ack_mids_[i].c_str();
    }
  }
  return nullptr;
}

const char* App::m19LookupPingAckBySeq(const uint16_t seq) const {
  if (seq == 0) return nullptr;
  for (size_t i = 0; i < kM19PingTagMap; ++i) {
    if (ping_ack_seqs_[i] == seq && ping_ack_mids_[i].length() > 0) {
      return ping_ack_mids_[i].c_str();
    }
  }
  return nullptr;
}

bool App::m19ApplyRadioProfile(const char* profile_id) {
  const char* id = profile_id && profile_id[0] ? profile_id : kM19RfProfileMedium;
  float bw = 125.0f;
  uint8_t sf = 7;
  uint8_t cr = 5;
  uint16_t pre = 8;
  if (strcasecmp(id, kM19RfProfileFast) == 0 || strcasecmp(id, kM19RfProfileFastBw250) == 0 ||
      strcasecmp(id, kM19RfProfilePingReady) == 0) {
    bw = 250.0f;
    pre = 6;
  }
  // current_long_range / bench_medium keep SF7/125/8
  if (!lora_.applyModemParams(bw, sf, cr, pre)) {
    logger_.warn("m19", "rf_profile_apply_failed");
    return false;
  }
  rf_profile_id_ = id;
  logger_.info("m19", "rf_profile_applied");
  return true;
}

void App::m19FillRadioProfileJson(JsonObject p) const {
  p["profile_id"] = rf_profile_id_;
  p["frequency"] = kLoraFreqMhz;
  p["bandwidth"] = lora_.bandwidthKhz();
  p["bandwidth_hz"] = static_cast<long>(lora_.bandwidthKhz() * 1000.0f);
  p["spreading_factor"] = lora_.spreadingFactor();
  p["coding_rate"] = lora_.codingRate();
  p["preamble"] = lora_.preambleLen();
  p["sync_word"] = kLoraSyncWord;
  p["tx_power_dbm"] = lora_.txPowerDbm();
  p["payload_budget"] = 24;
  p["estimated_ping_airtime_ms"] = 0;
  p["firmware_role"] = "tx";
  p["physical_output"] = false;
  p["binary_air"] = m19BinaryAirActive();
  p["binary_ping_bytes"] = static_cast<int>(kM19PingBinaryBytes);
  p["binary_ping_version"] = static_cast<int>(kM19BinaryPingVersion);
  p["active_air_format"] = m19BinaryAirActive() ? "binary_12b" : "ultra_compact";
  p["cad_policy"] = cad_policy_;
  p["quiet_mode_level"] = quiet_mode_level_;
  p["last_tx_duration_ms"] = lora_.lastTxDurationMs();
  p["cad_busy_count"] = lora_.cadBusyCount();
  p["cad_attempt_count"] = lora_.cadAttemptCount();
  if (cmd_radio_profile_known_) {
    p["cmd_profile_id"] = cmd_reported_profile_;
    p["cmd_bandwidth"] = cmd_reported_bw_khz_;
    p["cmd_bandwidth_hz"] = static_cast<long>(cmd_reported_bw_khz_ * 1000.0f);
    p["cmd_spreading_factor"] = cmd_reported_sf_;
    p["cmd_binary_air"] = cmd_reported_binary_air_;
    const bool bw_match =
        fabsf(lora_.bandwidthKhz() - cmd_reported_bw_khz_) < 0.5f && cmd_reported_bw_khz_ > 0.0f;
    p["rf_profile_match"] = bw_match && (cmd_reported_sf_ == lora_.spreadingFactor());
    p["binary_air_match"] = (m19BinaryAirActive() == cmd_reported_binary_air_);
  } else {
    p["rf_profile_match"] = false;
    p["binary_air_match"] = false;
    p["cmd_radio_profile_known"] = false;
  }
}

void App::m19FillAirCapabilitiesJson(JsonObject p) const {
  p["supports_binary_ping_air"] = true;
  p["binary_ping_version"] = static_cast<int>(kM19BinaryPingVersion);
  p["max_payload_bytes"] = static_cast<int>(kM19PingBinaryBytes);
  p["active_air_format"] = m19BinaryAirActive() ? "binary_12b" : "ultra_compact";
  p["binary_air"] = m19BinaryAirActive();
  p["firmware_role"] = "tx";
  p["physical_output"] = false;
  if (cmd_radio_profile_known_) {
    p["cmd_supports_binary_ping_air"] = true;
    p["cmd_binary_air"] = cmd_reported_binary_air_;
    p["cmd_active_air_format"] = cmd_reported_binary_air_ ? "binary_12b" : "ultra_compact";
    p["binary_air_match"] = (m19BinaryAirActive() == cmd_reported_binary_air_);
  }
}

void App::m19RequestCommanderRadioProfile() {
  JsonDocument air;
  air["v"] = 1;
  air["t"] = kLoraRadioProfileQuery;
  air["mid"] = String("rfpq") + String(millis() % 1000000);
  air["ok"] = 1;
  air["bin"] = m19BinaryAirActive() ? 1 : 0;
  air["rfp"] = rf_profile_id_;
  enqueueJson(air, kLoraRadioProfileQuery, MsgPriority::PRIORITY_HIGH, false);
  processTxQueue();
}

bool App::m19TryListenBeforeTalk(const MsgPriority priority, const char* type_hint) {
  if (!kM19LoopbackEnabled || !kM19ListenBeforeTalk) return true;
  const bool is_ping = type_hint && (strcmp(type_hint, kLoraLoopbackPing) == 0 ||
                                     strcmp(type_hint, "lb_ping") == 0 ||
                                     strcmp(type_hint, kLoraLoopbackPong) == 0 ||
                                     strcmp(type_hint, "lb_pong") == 0);
  // R6 CAD policies for ping slot.
  if (cad_policy_ == kM19CadPolicyOffProbeOnly) {
    soft_lbt_active_ = true;
    return true;
  }
  if (is_ping && (cad_policy_ == kM19CadPolicyBackgroundOnly ||
                  cad_policy_ == kM19CadPolicyReplySlotSkip)) {
    // Reserved RX/TX ping slot — skip CAD for ping/pong; background still uses CAD below.
    soft_lbt_active_ = true;
    return true;
  }
  const unsigned long now = millis();
  if (lbt_backoff_until_ms_ > now) {
    ++tx_backoff_count_;
    return false;
  }

  // Soft-LBT: defer non-critical TX if RX was very recent.
  const unsigned long last_rx = lora_.lastRxMs();
  if (last_rx > 0 && (now - last_rx) < kM19SoftLbtRecentRxMs) {
    if (priority != MsgPriority::PRIORITY_CRITICAL && !isLoopbackLoraType(type_hint)) {
      ++soft_lbt_defer_count_;
      soft_lbt_active_ = true;
      lbt_backoff_until_ms_ =
          now + kM19BusyBackoffMinMs + (random(kM19BusyBackoffMaxMs - kM19BusyBackoffMinMs + 1));
      ++tx_backoff_count_;
      return false;
    }
  }

  // During active echo wait, never TX non-urgent (already handled); for loopback P1 still CAD.
  if (!kM19CadEnabled) {
    soft_lbt_active_ = true;
    cad_hardware_active_ = false;
    return true;
  }

  cad_hardware_active_ = lora_.cadHardwareAvailable();
  if (!cad_hardware_active_) {
    soft_lbt_active_ = true;
    return true;
  }

  // P0/P1: CAD with short retries; P2–P4: single CAD, defer if busy.
  const uint8_t max_attempts =
      (priority == MsgPriority::PRIORITY_CRITICAL || priority == MsgPriority::PRIORITY_HIGH)
          ? kM19MaxTxAttempts
          : 1;
  for (uint8_t attempt = 0; attempt < max_attempts; ++attempt) {
    const auto cad = lora_.scanChannelActivity();
    if (cad == LoraJsonLink::CadResult::Free) {
      soft_lbt_active_ = false;
      return true;
    }
    if (cad == LoraJsonLink::CadResult::Unavailable || cad == LoraJsonLink::CadResult::Error) {
      soft_lbt_active_ = true;
      cad_hardware_active_ = false;
      return true;  // soft-LBT fallback
    }
    // Busy
    soft_lbt_active_ = false;
    const unsigned long backoff =
        kM19BusyBackoffMinMs + static_cast<unsigned long>(random(kM19BusyBackoffMaxMs - kM19BusyBackoffMinMs + 1));
    lbt_backoff_until_ms_ = millis() + backoff;
    ++tx_backoff_count_;
    if (attempt + 1 >= max_attempts) return false;
    delay(static_cast<uint32_t>(backoff));
  }
  return false;
}

bool App::requiresAckForType(const char* type) const {
  if (!type) return false;
  return strcmp(type, "stop") == 0;
}

bool App::transmitNow(const String& line, const char* type_hint, const MsgPriority priority,
                       const bool requires_ack, const String& mid) {
  const unsigned long now = millis();
  if (m19ShouldDeferNonUrgentTx(priority, type_hint)) {
    if (priority == MsgPriority::PRIORITY_LOW) ++p4_muted_count_;
    else if (priority == MsgPriority::PRIORITY_NORMAL) ++p3_deferred_count_;
    else ++p2_deferred_count_;
    return false;
  }
  if (!m19TryListenBeforeTalk(priority, type_hint)) {
    return false;
  }
  if (now - last_lora_tx_ms_ < kMinLoraTxIntervalMs) {
    ++tx_queue_.tx_rate_limit_count;
    tx_queue_.last_rate_limit_ms = now;
    return false;
  }
  // R7: binary air for lb_ping (12B) — USB mid kept for expand via ack_tag/seq map.
  if (kM19LoopbackEnabled && m19BinaryAirActive() && type_hint &&
      (strcmp(type_hint, kLoraLoopbackPing) == 0 || strcmp(type_hint, "lb_ping") == 0)) {
    JsonDocument doc;
    if (!deserializeJson(doc, line)) {
      const char* nsu_mid = doc["ack"] | mid.c_str();
      const uint16_t seq = static_cast<uint16_t>(doc["p"]["seq"] | 0);
      const uint8_t attempt = static_cast<uint8_t>(doc["p"]["a"] | doc["p"]["attempt"] | 0);
      const uint16_t ack_tag = m19HashTag16(nsu_mid);
      m19RememberPingAckTag(ack_tag, nsu_mid, seq);
      uint8_t flags = kM19BinFlagPoFalse | kM19BinFlagEcho;
      if (attempt > 0) flags |= kM19BinFlagRetry;
      uint8_t buf[kM19BinPacketLen];
      m19PackBinPingPong(buf, sizeof(buf), kM19BinTypePing, seq, flags, attempt, ack_tag, 0,
                         static_cast<uint16_t>(millis() & 0xFFFF));
      if (!lora_.sendBinary(buf, kM19BinPacketLen, kLoraLoopbackPing)) return false;
      last_lora_tx_ms_ = millis();
      protocol_.onTx(type_hint, kM19BinPacketLen);
      tx_queue_.sent_by_priority[static_cast<uint8_t>(priority)]++;
      ++p1_sent_count_;
      noteLoraPingTransmitted(line, type_hint);
      logger_.info("lora_tx", "lb_ping_bin");
      return true;
    }
  }
  if (!lora_.sendLine(line, type_hint)) return false;
  last_lora_tx_ms_ = millis();
  protocol_.onTx(type_hint, line.length());
  tx_queue_.sent_by_priority[static_cast<uint8_t>(priority)]++;
  if (priority == MsgPriority::PRIORITY_CRITICAL) ++p0_sent_count_;
  else if (priority == MsgPriority::PRIORITY_HIGH) ++p1_sent_count_;
  logger_.info("lora_tx", type_hint ? type_hint : "msg");
  if (requires_ack) ack_.registerPending(mid, line, type_hint, priority);
  noteLoraPingTransmitted(line, type_hint);
  return true;
}

bool App::enqueueJson(JsonDocument& doc, const char* type_hint, const MsgPriority priority,
                       const bool requires_ack) {
  String line;
  if (serializeJson(doc, line) == 0) return false;
  if (line.length() > kMaxLoraPacketBytes) {
    protocol_.onDroppedOversizedTx(type_hint, line.length());
    logger_.warn("lora", "oversized_drop");
    return false;
  }
  String mid = doc["mid"] | doc["message_id"] | "";
  if (mid.length() == 0) mid = String("tx-") + String(millis());
  if (transmitNow(line, type_hint, priority, requires_ack, mid)) {
    if (kM19LoopbackEnabled && isLoopbackLoraType(type_hint)) {
      ++radio_loopback_sent_count_;
      // RX window starts after actual radio TX (not queue enqueue time).
      last_loopback_air_ms_ = millis();
      last_loopback_was_ping_ =
          (type_hint && (strcmp(type_hint, kLoraLoopbackPing) == 0 || strcmp(type_hint, "lb_ping") == 0));
      ++echo_rx_window_open_count_;
      loopback_pending_seq_ = doc["p"]["seq"] | loopback_pending_seq_;
      loopback_pending_since_ms_ = millis();
      const char* nsu_mid = doc["ack"] | doc["nsu_mid"] | mid.c_str();
      const char* vid = doc["to"] | "";
      const int32_t seq = doc["p"]["seq"] | 0;
      sendLoopbackUsbStage("tx_radio_sent", nsu_mid, vid, seq, true, true, "on_air");
    }
    return true;
  }
  return tx_queue_.enqueue(line, type_hint, priority, requires_ack, mid);
}

void App::processTxQueue() {
  if (tx_queue_.empty()) return;
  // Half-duplex R2: do not churn/re-queue non-urgent TX while waiting for echo.
  // Loopback/critical are sent via transmitNow immediately on enqueue path.
  if (m19InEchoWaitWindow()) {
    ++loopback_mute_window_count_;
    ++p3_deferred_count_;
    return;
  }
  const unsigned long now = millis();
  if (now - last_lora_tx_ms_ < kMinLoraTxIntervalMs) return;
  QueuedLoraMessage msg;
  if (!tx_queue_.pop(msg)) return;
  if (!transmitNow(msg.line, msg.type_hint.c_str(), msg.priority, msg.requires_ack, msg.mid)) {
    tx_queue_.enqueue(msg.line, msg.type_hint.c_str(), msg.priority, msg.requires_ack, msg.mid);
  } else if (kM19LoopbackEnabled && isLoopbackLoraType(msg.type_hint.c_str())) {
    ++radio_loopback_sent_count_;
    last_loopback_air_ms_ = millis();
    last_loopback_was_ping_ =
        (strcmp(msg.type_hint.c_str(), kLoraLoopbackPing) == 0 ||
         strcmp(msg.type_hint.c_str(), "lb_ping") == 0);
    loopback_pending_since_ms_ = millis();
    sendLoopbackUsbStage("tx_radio_sent", msg.mid.c_str(), "", 0, true, true, "on_air");
  }
}

bool App::isLoopbackLoraType(const char* type_hint) const {
  if (!type_hint || !type_hint[0]) return false;
  return strcmp(type_hint, kLoraLoopbackPing) == 0 || strcmp(type_hint, "lb_ping") == 0 ||
         strcmp(type_hint, kLoraLoopbackIntent) == 0 || strcmp(type_hint, "lb_intent") == 0 ||
         strcmp(type_hint, kLoraLoopbackNeutral) == 0 || strcmp(type_hint, "lb_neut") == 0;
}

void App::sendLoopbackUsbStage(const char* stage, const char* ack_mid, const char* vehicle_id,
                               int32_t seq, bool accepted, bool routed, const char* reason) {
  if (!kM19LoopbackEnabled || !kUsbSerialNsuEnabled) return;
  JsonDocument lb_ack;
  lb_ack["v"] = 1;
  lb_ack["src"] = "tx";
  lb_ack["dst"] = "nsu";
  lb_ack["t"] = "control_loopback_ack";
  if (ack_mid && ack_mid[0]) lb_ack["ack"] = ack_mid;
  lb_ack["ok"] = accepted;
  lb_ack["ts"] = millis();
  JsonObject p = lb_ack["p"].to<JsonObject>();
  p["stage"] = stage ? stage : "gateway_ack";
  p["accepted"] = accepted;
  p["routed"] = routed;
  p["physical_output_enabled"] = false;
  p["loopback"] = true;
  if (vehicle_id && vehicle_id[0]) p["vehicle_id"] = vehicle_id;
  if (seq != 0) p["seq"] = seq;
  if (reason && reason[0]) p["reason"] = reason;
  nsu_uplink_.sendJsonLine(lb_ack);
}

void App::processLoopbackTxQueue() {
  if (!kM19LoopbackEnabled || loopback_tx_queue_.empty()) return;
  const unsigned long now = millis();
  if (now - last_lora_tx_ms_ < kMinLoraTxIntervalMs) return;
  LoopbackQueuedItem item;
  if (!loopback_tx_queue_.popReady(item)) return;
  const MsgPriority pri =
      item.is_priority ? MsgPriority::PRIORITY_CRITICAL : MsgPriority::PRIORITY_HIGH;
  if (!transmitNow(item.line, item.type_hint.c_str(), pri, false, item.nsu_mid)) {
    String reason;
    String superseded;
    if (!loopback_tx_queue_.admit(item.line, item.type_hint.c_str(), item.nsu_mid, item.vehicle_id,
                                  item.seq, item.is_neutral, item.is_priority, reason,
                                  &superseded)) {
      sendLoopbackUsbStage("gateway_ack", item.nsu_mid.c_str(), item.vehicle_id.c_str(), item.seq,
                           false, false, reason.length() > 0 ? reason.c_str() : "rate_limited");
      loopback_tx_queue_.noteDrop("rate_limited");
    } else if (superseded.length() > 0) {
      sendLoopbackUsbStage("gateway_ack", superseded.c_str(), item.vehicle_id.c_str(), 0, false,
                           false, "seq_superseded");
    }
    return;
  }
  ++radio_loopback_sent_count_;
  last_loopback_air_ms_ = millis();
  sendLoopbackUsbStage("tx_radio_sent", item.nsu_mid.c_str(), item.vehicle_id.c_str(), item.seq,
                       true, true, "on_air");
}

void App::processAckTimeouts() {
  PendingAck retry;
  ack_.checkTimeouts(millis(), retry);
  if (retry.active && retry.line.length() > 0) {
    logger_.warn("ack", "ack_retry");
    transmitNow(retry.line, retry.type_hint.c_str(), retry.priority, true, retry.mid);
  }
}

void App::sendTxHeartbeat() {
  JsonDocument hb;
  hb["v"] = 1;
  hb["t"] = "tx_hb";
  hb["seq"] = ++tx_seq_;
  hb["mid"] = String("tx-") + String(tx_seq_);
  hb["ts"] = millis();
  hb["tx"] = transmitter_id_;
  hb["mode"] = operationModeToString(mode_.operationMode());
  enqueueJson(hb, "tx_hb", MsgPriority::PRIORITY_HIGH, false);
}

void App::maybeEmitLinkQualitySnapshot() {
  // Read-only ~1 Hz link_quality_snapshot to ARGO over USB NSU.
  if (!gatewayEnabled() || !kUsbSerialNsuEnabled) return;
  if (millis() - last_lq_snap_ms_ < 1000) return;
  last_lq_snap_ms_ = millis();

  JsonDocument out;
  out["v"] = 1;
  out["src"] = "tx";
  out["dst"] = "nsu";
  out["t"] = "link_quality_snapshot";
  out["mid"] = String("tx-lq-") + String(millis() % 1000000);
  out["ts"] = millis();
  JsonObject p = out["p"].to<JsonObject>();
  p["gateway_id"] = transmitter_id_;
  p["active_link"] = link_manager_.activeLinkName();
  const String vid = bound_ ? bound_vehicle_id_ : selected_vehicle_id_;
  if (vid.length() > 0 && !vid.equalsIgnoreCase("unknown")) p["vehicle_id"] = vid;
  FleetEntry* e = vid.length() > 0 ? findFleetEntry(vid) : nullptr;
  if (!e && fleet_count_ == 1) e = &fleet_[0];
  if (e) {
    if (e->hardware_uid.length() > 0 && !e->hardware_uid.equalsIgnoreCase("unknown")) {
      p["hardware_uid"] = e->hardware_uid;
      p["hid"] = e->hardware_uid;
    }
    if (e->vehicle_id.length() > 0 && !e->vehicle_id.equalsIgnoreCase("unknown")) {
      p["vehicle_id"] = e->vehicle_id;
      p["vid"] = e->vehicle_id;
    }
  }
  if (protocol_.rssi_last != 0) {
    p["rssi"] = protocol_.rssi_last;
  } else if (e && e->rssi_last != 0) {
    p["rssi"] = e->rssi_last;
  } else {
    p["reason"] = "rssi_unavailable";
  }
  if (protocol_.snr_last != 0.0f) {
    p["snr"] = protocol_.snr_last;
  } else if (e) {
    p["snr"] = e->snr_last;
  }
  p["packet_loss"] = protocol_.packet_loss_percent;
  p["rtt_ms"] = protocol_.last_rtt_ms;
  p["last_seen"] = protocol_.last_seen_ms;
  p["link_state"] = linkPresenceToString(computeLinkPresence(protocol_.last_seen_ms, millis()));
  JsonObject counters = p["counters"].to<JsonObject>();
  counters["lora_rx_count"] = lora_.rxCount();
  counters["lora_tx_count"] = lora_.txCount();
  counters["lora_drop_count"] = protocol_.dropped_oversized_tx_count + protocol_.oversized_rx_count;
  counters["lora_last_rx_ms"] = protocol_.last_seen_ms;
  counters["lora_last_tx_ms"] = last_lora_tx_ms_;
  counters["queue_depth"] = tx_queue_.length();
  counters["tx_rate_limit_count"] = tx_queue_.tx_rate_limit_count;
  JsonObject drops = p["drop_reasons"].to<JsonObject>();
  drops["too_large"] = protocol_.dropped_oversized_tx_count;
  drops["malformed"] = protocol_.parse_errors;
  drops["not_allowed"] = 0;
  drops["no_route"] = 0;
  drops["queue_full"] = 0;
  drops["radio_error"] = 0;
  if (protocol_.last_oversized_type.length() > 0) {
    drops["last_too_large_type"] = protocol_.last_oversized_type;
  }
  if (!nsu_uplink_.sendJsonLine(out)) {
    logger_.warn("nsu_drop", "lq_snap queue_full");
    return;
  }
  logger_.info("nsu_fwd", "link_quality_snapshot");
}

void App::sendRangePacket() {
  JsonDocument rng;
  ++range_test_.seq;
  const String mid = String("tx-rng-") + String(range_test_.seq);
  rng["v"] = 1;
  rng["t"] = "rng";
  rng["mid"] = mid;
  rng["seq"] = range_test_.seq;
  rng["ts"] = millis();
  if (enqueueJson(rng, "rng", MsgPriority::PRIORITY_LOW, false)) {
    ++range_test_.sent;
    range_test_.lost = range_test_.sent - range_test_.received;
    range_test_.delivery_percent =
        range_test_.sent > 0 ? 100.0f * range_test_.received / range_test_.sent : 0.0f;
  }
}

void App::sendAck(const char* ack_mid, const bool ok, const char* from_id) {
  JsonDocument ack;
  ack["v"] = 1;
  ack["t"] = "ack";
  ack["mid"] = String("tx-ack-") + String(millis());
  ack["ack"] = ack_mid;
  ack["ok"] = ok;
  ack["from"] = from_id ? from_id : transmitter_id_.c_str();
  enqueueJson(ack, "ack", MsgPriority::PRIORITY_HIGH, false);
}

void App::onLoraLine(const String& line, const int rssi, const float snr) {
  if (line.length() > kMaxLoraPacketBytes) protocol_.onOversizedRx(line.length());
  JsonDocument doc;
  if (deserializeJson(doc, line)) {
    protocol_.onParseError();
    logger_.warn("lora", "parse_error");
    return;
  }
  const char* mid = protocolGetMid(doc);
  if (mid && mid[0] && dedupe_.isDuplicate(mid)) {
    logger_.info("lora", "duplicate_message");
    // Duplicate live traffic still refreshes peer TTL (read-only observation).
    notePeerPacket(doc, rssi, snr, false);
    if (protocolTypeIs(doc, "stop", "stop_control")) sendAck(mid, true, vehicle_id_.c_str());
    return;
  }
  if (mid && mid[0]) dedupe_.remember(mid);
  handleIncomingJson(doc, rssi, snr);
}

void App::handleIncomingJson(JsonDocument& doc, const int rssi, const float snr) {
  const char* type = protocolGetType(doc);
  protocol_.onRx(type, strlen(type), rssi, snr);
  logger_.info("lora_rx", type);

  if (protocolTypeIs(doc, "nsu_cmd", "nsu_control")) {
    if (!nsuControlAllowed()) {
      logger_.warn("routing", "nsu_control_blocked");
      return;
    }
    logger_.info("routing", "nsu_command_rx");
    return;
  }

  if (kM19LoopbackEnabled && protocolTypeIs(doc, kLoraRadioProfileReply, nullptr)) {
    cmd_reported_bw_khz_ = doc["bw"] | doc["p"]["bandwidth"] | 0.0f;
    cmd_reported_sf_ = static_cast<uint8_t>(doc["sf"] | doc["p"]["spreading_factor"] | 0);
    cmd_reported_profile_ = doc["rfp"] | doc["p"]["profile_id"] | "";
    cmd_reported_binary_air_ = doc["bin"] | doc["p"]["binary_air"] | false;
    cmd_radio_profile_known_ = cmd_reported_bw_khz_ > 0.0f;
    if (kUsbSerialNsuEnabled) {
      JsonDocument note;
      note["v"] = 1;
      note["src"] = "tx";
      note["dst"] = "nsu";
      note["t"] = kNsuRadioProfileReport;
      note["ok"] = true;
      note["ts"] = millis();
      JsonObject p = note["p"].to<JsonObject>();
      m19FillRadioProfileJson(p);
      p["source"] = "cmd_air_reply";
      nsu_uplink_.sendJsonLine(note);
    }
    logger_.info("m19", "cmd_radio_profile_rx");
    return;
  }

  if (protocolTypeIs(doc, "bind_ack", nullptr)) {
    handleBindAck(doc);
    return;
  }

  if (protocolTypeIs(doc, "unbind_ack", nullptr)) {
    handleUnbindAck(doc);
    return;
  }

  if (protocolTypeIs(doc, "veh_hb", "vehicle_heartbeat")) {
    FleetEntry* e = notePeerPacket(doc, rssi, snr, true);
    if (!e) return;
    String vid = e->vehicle_id.length() > 0 ? e->vehicle_id : e->hardware_uid;
    const String nid = e->node_id;
    vehicle_id_ = vid;
    node_id_ = nid;
    protocol_.updateSeq(protocolGetSeq(doc));
    if (bound_ && bound_vehicle_id_ == vid) bound_node_id_ = nid;
    updateBindFromVehicleHeartbeat(vid, nid, doc.as<JsonObjectConst>());
    failsafe_vehicle_lost_ = false;
    refreshModeBlockReason();
    // M19: surface Commander reverse-path counters from heartbeat (compact fields).
    if (kM19LoopbackEnabled && kUsbSerialNsuEnabled &&
        (!doc["lb_rx"].isNull() || !doc["tx_age"].isNull() || !doc["lb_echo"].isNull())) {
      JsonDocument note;
      note["v"] = 1;
      note["src"] = "tx";
      note["dst"] = "nsu";
      note["t"] = "commander_reverse_hint";
      note["ts"] = millis();
      JsonObject p = note["p"].to<JsonObject>();
      p["physical_output_enabled"] = false;
      p["vehicle_id"] = vid;
      p["hardware_uid"] = e->hardware_uid;
      p["commander_tx_age_ms"] = doc["tx_age"] | -1;
      p["commander_loopback_rx"] = doc["lb_rx"] | 0;
      p["commander_loopback_echo"] = doc["lb_echo"] | 0;
      p["commander_loopback_reject"] = doc["lb_rej"] | 0;
      p["commander_ping_rx"] = doc["ping_rx"] | 0;
      p["rssi"] = rssi;
      p["snr"] = snr;
      nsu_uplink_.sendJsonLine(note);
    }
    if (gatewayEnabled() && kUsbSerialNsuEnabled) {
      link_manager_.noteLoraRx("lora_heltec", rssi, snr);
      forwardLoraToNsu(doc, type, rssi, snr);
    }
    return;
  }

  if (protocolTypeIs(doc, "pong", nullptr)) {
    notePeerPacket(doc, rssi, snr, false);
    if (gatewayEnabled() && kUsbSerialNsuEnabled) {
      link_manager_.noteLoraRx("lora_heltec", rssi, snr);
      handleNsuPongFromLora(doc, rssi, snr);
    }
    return;
  }

  if (protocolTypeIs(doc, "ack", nullptr)) {
    PendingAck retry;
    if (ack_.onAck(doc["ack"] | "", doc["ok"] | true, retry)) {
      stop_ack_status_ = "acked";
      logger_.info("ack", "stop_control_ack");
    }
    if (gatewayEnabled() && kUsbSerialNsuEnabled) {
      link_manager_.noteLoraRx("lora_heltec", rssi, snr);
      forwardLoraToNsu(doc, type, rssi, snr);
    }
    return;
  }

  if (protocolTypeIs(doc, "rng_ack", nullptr)) {
    ++range_test_.received;
    range_test_.last_rssi = doc["rssi"] | rssi;
    range_test_.last_snr = doc["snr"] | snr;
    if (range_test_.last_rssi > range_test_.best_rssi) range_test_.best_rssi = range_test_.last_rssi;
    if (range_test_.last_rssi < range_test_.worst_rssi || range_test_.worst_rssi == 0)
      range_test_.worst_rssi = range_test_.last_rssi;
    if (range_test_.last_snr > range_test_.best_snr) range_test_.best_snr = range_test_.last_snr;
    if (range_test_.last_snr < range_test_.worst_snr) range_test_.worst_snr = range_test_.last_snr;
    range_test_.lost = range_test_.sent - range_test_.received;
    range_test_.delivery_percent =
        range_test_.sent > 0 ? 100.0f * range_test_.received / range_test_.sent : 0.0f;
    if (gatewayEnabled() && kUsbSerialNsuEnabled) {
      link_manager_.noteLoraRx("lora_heltec", rssi, snr);
      forwardLoraToNsu(doc, type, rssi, snr);
    }
    return;
  }

  if (protocolTypeIs(doc, "raw", "raw_test")) {
    protocol_.onRawRx(doc["txt"] | "");
    if (gatewayEnabled() && kUsbSerialNsuEnabled) {
      link_manager_.noteLoraRx("lora_heltec", rssi, snr);
      forwardLoraToNsu(doc, type, rssi, snr);
    }
    return;
  }

  if (protocolTypeIs(doc, "passport_snapshot", nullptr) ||
      protocolTypeIs(doc, "device_identity_unknown", nullptr) ||
      protocolTypeIs(doc, "vehicle_identity_ack", nullptr) ||
      protocolTypeIs(doc, "vehicle_status", nullptr) ||
      protocolTypeIs(doc, "passport", nullptr) || protocolTypeIs(doc, "id_unk", nullptr) ||
      protocolTypeIs(doc, "id_ack", nullptr) || protocolTypeIs(doc, "v_st", nullptr) ||
      protocolTypeIs(doc, "ng", nullptr) || protocolTypeIs(doc, "ni", nullptr) ||
      protocolTypeIs(doc, "nav_snap", "navigation_snapshot") ||
      protocolTypeIs(doc, "fc_snap", "flight_controller_snapshot") ||
      protocolTypeIs(doc, "peri_snap", "peripherals_snapshot") ||
      protocolTypeIs(doc, "bat_snap", "battery_snapshot") ||
      protocolTypeIs(doc, "lq_snap", "link_quality_snapshot") ||
      protocolTypeIs(doc, "cbi", "control_block_inventory") ||
      protocolTypeIs(doc, "cst", "control_status_snapshot") ||
      protocolTypeIs(doc, "lb_pong", "control_loopback_pong") ||
      protocolTypeIs(doc, "lb_iecho", "control_loopback_intent_echo") ||
      protocolTypeIs(doc, "lb_necho", "control_neutral_echo")) {
    // Any valid vehicle packet refreshes peer last_seen (LoRa hysteresis).
    // Peer table is keyed by hardware_uid — never by ARGO local bind.
    FleetEntry* e = notePeerPacket(doc, rssi, snr, false);
    if (e) {
      if (protocolTypeIs(doc, "passport_snapshot", nullptr) ||
          protocolTypeIs(doc, "passport", nullptr)) {
        e->passport_seen = true;
      }
      if (protocolTypeIs(doc, "device_identity_unknown", nullptr) ||
          protocolTypeIs(doc, "vehicle_identity_ack", nullptr) ||
          protocolTypeIs(doc, "id_unk", nullptr) || protocolTypeIs(doc, "id_ack", nullptr)) {
        e->identity_seen = true;
      }
    }
    if (gatewayEnabled() && kUsbSerialNsuEnabled) {
      link_manager_.noteLoraRx("lora_heltec", rssi, snr);
      forwardLoraToNsu(doc, type, rssi, snr);
    }
    return;
  }

  // Catch-all: any other valid packet with hid/vid/from still counts as a live peer.
  if (notePeerPacket(doc, rssi, snr, false)) {
    if (gatewayEnabled() && kUsbSerialNsuEnabled) {
      link_manager_.noteLoraRx("lora_heltec", rssi, snr);
      forwardLoraToNsu(doc, type, rssi, snr);
    }
    return;
  }

  protocol_.onUnknownType();
}

void App::updateFailsafe() {
  if (bound_ && manual_enabled_ && !isVehicleOnline(bound_vehicle_id_)) {
    if (!failsafe_vehicle_lost_) {
      failsafe_vehicle_lost_ = true;
      manual_enabled_ = false;
      last_stop_reason_ = "vehicle_lost";
      logger_.warn("failsafe", "failsafe_triggered vehicle_lost");
    }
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
  s.last_seen_age_ms = protocol_.last_seen_ms > 0 ? millis() - protocol_.last_seen_ms : 0;
  link_history_.addSample(s);
}

bool App::sendProtocolPing(String& error_out) {
  const String target = bound_ ? bound_vehicle_id_ : selected_vehicle_id_;
  if (target.length() == 0) {
    error_out = "select or bind vehicle first";
    return false;
  }
  JsonDocument ping;
  const String mid = String("tx-ping-") + String(millis());
  ping["v"] = 1;
  ping["t"] = "ping";
  ping["mid"] = mid;
  ping["ts"] = millis();
  ping["from"] = transmitter_id_;
  ping["to"] = target;
  if (!enqueueJson(ping, "ping", MsgPriority::PRIORITY_HIGH, false)) {
    error_out = "send failed";
    return false;
  }
  protocol_.onPingSent(mid, millis());
  return true;
}

bool App::sendRawTest(String& error_out) {
  JsonDocument raw;
  raw["v"] = 1;
  raw["t"] = "raw";
  raw["mid"] = String("tx-raw-") + String(millis());
  raw["ts"] = millis();
  raw["txt"] = "TX_RAW_TEST";
  if (!enqueueJson(raw, "raw", MsgPriority::PRIORITY_LOW, false)) {
    error_out = "send failed";
    return false;
  }
  protocol_.onRawTx();
  return true;
}

void App::resetProtocolStats() {
  protocol_.resetStats();
  lora_.resetStats();
  tx_queue_.resetStats();
  dedupe_.reset();
}

FleetEntry* App::findFleetEntry(const String& vehicle_id) {
  if (vehicle_id.length() == 0) return nullptr;
  for (int i = 0; i < fleet_count_; ++i) {
    if (fleet_[i].vehicle_id == vehicle_id) return &fleet_[i];
    if (fleet_[i].hardware_uid == vehicle_id) return &fleet_[i];
  }
  return nullptr;
}

const FleetEntry* App::findFleetEntry(const String& vehicle_id) const {
  if (vehicle_id.length() == 0) return nullptr;
  for (int i = 0; i < fleet_count_; ++i) {
    if (fleet_[i].vehicle_id == vehicle_id) return &fleet_[i];
    if (fleet_[i].hardware_uid == vehicle_id) return &fleet_[i];
  }
  return nullptr;
}

FleetEntry* App::findFleetEntryByHardwareUid(const String& hardware_uid) {
  if (hardware_uid.length() == 0) return nullptr;
  for (int i = 0; i < fleet_count_; ++i)
    if (fleet_[i].hardware_uid == hardware_uid) return &fleet_[i];
  return nullptr;
}

const FleetEntry* App::findFleetEntryByHardwareUid(const String& hardware_uid) const {
  if (hardware_uid.length() == 0) return nullptr;
  for (int i = 0; i < fleet_count_; ++i)
    if (fleet_[i].hardware_uid == hardware_uid) return &fleet_[i];
  return nullptr;
}

FleetEntry* App::upsertFleetEntry(const String& vehicle_id, const String& node_id) {
  // Legacy path: treat vehicle_id as provisional key when hardware_uid unknown.
  return upsertPeerByHardwareUid(vehicle_id, vehicle_id, node_id);
}

FleetEntry* App::upsertPeerByHardwareUid(const String& hardware_uid, const String& vehicle_id,
                                         const String& node_id) {
  // R5.2: never store placeholder "unknown" as hardware_uid key.
  String key = hardware_uid;
  if (key.equalsIgnoreCase("unknown") || key.equalsIgnoreCase("unassigned") ||
      key.equalsIgnoreCase("none") || key.equalsIgnoreCase("null")) {
    key = "";
  }
  String vid = vehicle_id;
  if (vid.equalsIgnoreCase("unknown") || vid.equalsIgnoreCase("unassigned")) {
    vid = "";
  }
  if (key.length() == 0) key = vid;
  if (key.length() == 0) return nullptr;
  // Reject pure placeholder keys.
  if (key.equalsIgnoreCase("unknown") || key.equalsIgnoreCase("unassigned")) return nullptr;

  FleetEntry* e = findFleetEntryByHardwareUid(key);
  if (!e && vid.length() > 0) e = findFleetEntry(vid);
  if (!e) {
    if (fleet_count_ >= kFleetMaxVehicles) return nullptr;
    e = &fleet_[fleet_count_++];
    e->hardware_uid = key;
  }
  if (hardware_uid.length() > 0 && !hardware_uid.equalsIgnoreCase("unknown")) {
    e->hardware_uid = hardware_uid;
  }
  if (vid.length() > 0 && vid != e->hardware_uid) e->vehicle_id = vid;
  else if (e->vehicle_id.length() == 0 && vid.length() > 0) e->vehicle_id = vid;
  if (node_id.length() > 0) e->node_id = node_id;
  return e;
}

FleetEntry* App::notePeerPacket(JsonDocument& doc, const int rssi, const float snr,
                                const bool count_as_heartbeat) {
  // Live peer = any valid read-only packet with identity in last N sec.
  // Never count bind_req / control as a connection.
  String hid = doc["hid"] | doc["hardware_uid"] | "";
  if (hid.length() == 0) {
    JsonVariantConst pvar = doc["p"];
    if (pvar.is<JsonObject>()) {
      JsonObjectConst p = pvar.as<JsonObjectConst>();
      hid = p["hardware_uid"] | p["hid"] | "";
    }
  }
  String vid = doc["vid"] | doc["vehicle_id"] | "";
  if (vid.length() == 0) {
    JsonVariantConst pvar = doc["p"];
    if (pvar.is<JsonObject>()) {
      JsonObjectConst p = pvar.as<JsonObjectConst>();
      vid = p["vehicle_id"] | p["vid"] | "";
    }
  }
  // Compact frames sometimes put identity only in "from".
  if (vid.length() == 0) {
    const char* from = doc["from"] | "";
    if (from[0] && strcmp(from, transmitter_id_.c_str()) != 0) vid = from;
  }
  String nid = doc["nid"] | doc["node_id"] | "";
  if (nid.length() == 0) {
    JsonVariantConst pvar = doc["p"];
    if (pvar.is<JsonObject>()) {
      JsonObjectConst p = pvar.as<JsonObjectConst>();
      nid = p["node_id"] | p["nid"] | "";
    }
  }
  if (hid.length() == 0 && vid.length() == 0) return nullptr;

  FleetEntry* e = upsertPeerByHardwareUid(hid, vid, nid);
  if (!e) return nullptr;
  e->last_seen_ms = millis();
  e->rssi_last = rssi;
  e->snr_last = snr;
  ++e->packet_count;
  const char* t = protocolGetType(doc);
  if (t && t[0]) e->last_packet_type = t;
  if (count_as_heartbeat) {
    ++e->heartbeat_count;
    const uint32_t seq = protocolGetSeq(doc);
    if (seq > 0 && e->has_seq && seq > e->last_seq + 1) e->packets_lost += (seq - e->last_seq - 1);
    if (seq > 0) {
      e->last_seq = seq;
      e->has_seq = true;
    }
  }
  updateFleetHealth(*e);
  return e;
}

bool App::isVehicleOnline(const String& vehicle_id) const {
  const FleetEntry* e = findFleetEntry(vehicle_id);
  if (!e) return false;
  return linkPresenceIsConnected(computeLinkPresence(e->last_seen_ms, millis()));
}

int App::countOnlineFleet() const { return countLivePeers(); }

int App::countPeersByState(const LinkPresenceState state) const {
  int n = 0;
  for (int i = 0; i < fleet_count_; ++i) {
    if (computeLinkPresence(fleet_[i].last_seen_ms, millis()) == state) ++n;
  }
  return n;
}

int App::countLivePeers() const {
  int n = 0;
  for (int i = 0; i < fleet_count_; ++i) {
    if (linkPresenceIsConnected(computeLinkPresence(fleet_[i].last_seen_ms, millis()))) ++n;
  }
  return n;
}

void App::appendPeerConnectionsJson(JsonObject p) const {
  // Read-only observation model — never counts ARGO local bind / bind_req as a connection.
  // Prefer connectedHint, but also treat recent NSU RX as USB session (same serial call stack).
  const bool usb_ok = nsu_connected_ || nsu_uplink_.hadRecentRx();
  const int online = countPeersByState(LinkPresenceState::ONLINE);
  const int stale = countPeersByState(LinkPresenceState::STALE);
  const int offline = countPeersByState(LinkPresenceState::OFFLINE);
  const int known = fleet_count_;
  const int live = online + stale;
  const bool lora_rx_recent =
      protocol_.last_seen_ms > 0 && (millis() - protocol_.last_seen_ms) <= kLinkStaleTtlMs;

  String last_pkt_type = "";
  unsigned long last_pkt_age = 0;
  for (int i = 0; i < fleet_count_; ++i) {
    if (fleet_[i].last_seen_ms == 0) continue;
    const unsigned long age = millis() - fleet_[i].last_seen_ms;
    if (last_pkt_type.length() == 0 || age < last_pkt_age) {
      last_pkt_age = age;
      last_pkt_type = fleet_[i].last_packet_type;
    }
  }

  p["usb_nsu_connected"] = usb_ok;
  p["peers_online"] = online;
  p["peers_stale"] = stale;
  p["peers_offline"] = offline;
  p["peers_known"] = known;
  p["peers_live"] = live;
  // Physical observation session = USB session + at least one live LoRa peer.
  p["observation_session_active"] = usb_ok && live > 0;
  // Backward-compatible field: live LoRa peers (not radio-driver stubs, not bind).
  p["connections_count"] = live;
  p["links_available"] = live;  // legacy alias used by older ARGO builds
  p["fleet_seen"] = known;
  p["lora_rx_recent"] = lora_rx_recent;
  if (last_pkt_type.length() > 0) {
    p["last_peer_packet_type"] = last_pkt_type;
    p["last_peer_packet_age_ms"] = last_pkt_age;
  }

  if (live == 0) {
    if (!usb_ok && known == 0 && !lora_rx_recent) {
      p["connections_zero_reason"] = "usb_and_lora_absent";
      p["connections_zero_reason_ru"] =
          "Нет USB-сессии А.Р.Г.О и нет LoRa-пиров. Локальная привязка в А.Р.Г.О не считается "
          "физическим подключением.";
    } else if (!usb_ok && known > 0) {
      p["connections_zero_reason"] = "usb_absent";
      p["connections_zero_reason_ru"] =
          "LoRa-пиры известны, но USB-сессия А.Р.Г.О не активна.";
    } else if (known == 0 && lora_rx_recent) {
      p["connections_zero_reason"] = "lora_rx_without_peer_uid";
      p["connections_zero_reason_ru"] =
          "LoRa-пакеты есть, но без hardware_uid/vehicle_id — пир не учтён в таблице.";
    } else if (known == 0) {
      p["connections_zero_reason"] = "no_lora_peers";
      p["connections_zero_reason_ru"] =
          "TX Gateway USB подключён, но LoRa-пиров ещё нет (нет пакетов с hardware_uid). "
          "Локальная привязка А.Р.Г.О не создаёт подключение на шлюзе.";
    } else {
      p["connections_zero_reason"] = "peers_offline";
      p["connections_zero_reason_ru"] =
          "Пиры известны, но все offline (нет свежих LoRa-пакетов >15 с).";
    }
  } else {
    p["connections_zero_reason"] = "";
    p["connections_zero_reason_ru"] = "";
  }

  // Merge into existing peers[] when present; otherwise create.
  JsonArray peers = p["peers"].is<JsonArray>() ? p["peers"].as<JsonArray>() : p["peers"].to<JsonArray>();
  while (peers.size() > 0) peers.remove(0);
  for (int i = 0; i < fleet_count_; ++i) {
    const FleetEntry& e = fleet_[i];
    const LinkPresenceState st = computeLinkPresence(e.last_seen_ms, millis());
    JsonObject row = peers.add<JsonObject>();
    row["hardware_uid"] = e.hardware_uid;
    row["vehicle_id"] = e.vehicle_id;
    row["node_id"] = e.node_id;
    row["link_state"] = linkPresenceToString(st);
    row["online"] = linkPresenceIsConnected(st);
    row["last_seen_age_ms"] = e.last_seen_ms > 0 ? millis() - e.last_seen_ms : 0;
    row["rssi_last"] = e.rssi_last;
    row["snr_last"] = e.snr_last;
    row["heartbeat_count"] = e.heartbeat_count;
    row["packet_count"] = e.packet_count;
    row["last_packet_type"] = e.last_packet_type;
    row["link_health_score"] = e.link_health_score;
    row["passport_seen"] = e.passport_seen;
    row["identity_seen"] = e.identity_seen;
    row["bound_on_tx"] = bound_ && (bound_vehicle_id_ == e.vehicle_id ||
                                    bound_vehicle_id_ == e.hardware_uid);
    // Explicit: ARGO local bind is not reflected here as a physical connection.
    row["argo_local_bind_is_not_connection"] = true;
  }
}

void App::updateFleetHealth(FleetEntry& entry) {
  int score = 100;
  const unsigned long age = entry.last_seen_ms > 0 ? millis() - entry.last_seen_ms : 99999;
  if (age > kLinkHealthDeadMs) score = 0;
  else if (age > kLinkHealthDegradeMs) score -= 40;
  else if (age > kLinkHealthOkMs) score -= 15;
  if (entry.rssi_last < -110) score -= 20;
  if (entry.snr_last < 0) score -= 10;
  entry.link_health_score = score < 0 ? 0 : score;
}

void App::loadPersistentBind() {
  tx_bind_record_ = TxPersistentBindRecord{};
  if (!tx_bind_storage_.load(tx_bind_record_)) {
    bind_runtime_state_ = BindState::UNBOUND;
    persisted_bind_ = false;
    bound_ = false;
    bind_last_error_ = "bind_record_invalid";
    logger_.warn("bind", "invalid_or_missing_record");
    return;
  }
  if (!tx_bind_record_.bound) {
    bind_runtime_state_ = BindState::UNBOUND;
    persisted_bind_ = false;
    bound_ = false;
    return;
  }
  if (!persistentBindTokenValid(tx_bind_record_.bind_token)) {
    bind_runtime_state_ = BindState::FAILED;
    persisted_bind_ = true;
    bound_ = false;
    bind_last_error_ = "token_missing";
    logger_.warn("bind", "token_missing");
    return;
  }
  applyPersistedBindToRuntime();
  bind_runtime_state_ = BindState::STALE;
  bind_last_error_ = "waiting_vehicle_heartbeat";
  logger_.info("bind", "persisted_bind_loaded");
}

void App::applyPersistedBindToRuntime() {
  persisted_bind_ = true;
  bound_ = true;
  bound_vehicle_id_ = tx_bind_record_.target_vehicle_id;
  bound_node_id_ = tx_bind_record_.target_node_id;
  selected_vehicle_id_ = bound_vehicle_id_;
  bind_token_ = tx_bind_record_.bind_token;
  bind_token_ref_ = tx_bind_record_.token_ref;
  bind_epoch_ = tx_bind_record_.bind_epoch;
  bound_at_ms_ = tx_bind_record_.created_ms;
}

bool App::savePersistentBind(const char* last_error) {
  tx_bind_record_.version = TxPersistentBindRecord::kVersion;
  tx_bind_record_.bound = bound_ && bind_token_.length() > 0;
  strlcpy(tx_bind_record_.target_vehicle_id, bound_vehicle_id_.c_str(),
          sizeof(tx_bind_record_.target_vehicle_id));
  strlcpy(tx_bind_record_.target_node_id, bound_node_id_.c_str(),
          sizeof(tx_bind_record_.target_node_id));
  strlcpy(tx_bind_record_.bound_tx_id, transmitter_id_.c_str(),
          sizeof(tx_bind_record_.bound_tx_id));
  strlcpy(tx_bind_record_.bind_token, bind_token_.c_str(), sizeof(tx_bind_record_.bind_token));
  persistentBindMakeTokenRef(tx_bind_record_.bind_token, tx_bind_record_.token_ref,
                             sizeof(tx_bind_record_.token_ref));
  bind_token_ref_ = tx_bind_record_.token_ref;
  tx_bind_record_.bind_epoch = bind_epoch_;
  if (tx_bind_record_.created_ms == 0) tx_bind_record_.created_ms = millis();
  tx_bind_record_.updated_ms = millis();
  if (last_error) strlcpy(tx_bind_record_.last_error, last_error, sizeof(tx_bind_record_.last_error));
  if (!tx_bind_storage_.save(tx_bind_record_)) {
    bind_last_error_ = "bind_save_failed";
    return false;
  }
  persisted_bind_ = tx_bind_record_.bound;
  return true;
}

void App::updateBindFromVehicleHeartbeat(const String& vid, const String& nid,
                                         JsonObjectConst hb) {
  if (!persisted_bind_ || bound_vehicle_id_ != vid) return;
  bound_node_id_ = nid.length() > 0 ? nid : bound_node_id_;
  last_bind_hb_ms_ = millis();

  const bool cmd_bound = hb["bind"] | hb["bound"] | false;
  const String cmd_btx = hb["btx"] | hb["bound_tx"] | "";
  const uint32_t cmd_epoch = hb["bep"] | hb["bind_epoch"] | 0;

  if (!cmd_bound) {
    const bool was_active = bind_runtime_state_ == BindState::BOUND ||
                            bind_runtime_state_ == BindState::RESTORED_BOUND;
    bind_runtime_state_ = BindState::FAILED;
    bind_last_error_ = was_active ? "cmd_unbound_local" : "cmd_not_bound";
    logger_.warn("bind", bind_last_error_.c_str());
    refreshModeBlockReason();
    return;
  }
  if (cmd_btx.length() > 0 && cmd_btx != transmitter_id_) {
    bind_runtime_state_ = BindState::FAILED;
    bind_last_error_ = "bound_to_other_tx";
    logger_.warn("bind", "bound_to_other_tx");
    refreshModeBlockReason();
    return;
  }
  if (bind_epoch_ > 0 && cmd_epoch > 0 && cmd_epoch != bind_epoch_) {
    bind_runtime_state_ = BindState::FAILED;
    bind_last_error_ = "bind_epoch_mismatch";
    refreshModeBlockReason();
    return;
  }
  if (cmd_epoch > 0) bind_epoch_ = cmd_epoch;

  if (bind_runtime_state_ == BindState::STALE || bind_runtime_state_ == BindState::LOST) {
    bind_runtime_state_ = BindState::RESTORED_BOUND;
    bind_last_error_ = "";
    logger_.info("bind", "bind_restored");
  } else if (bind_runtime_state_ == BindState::BOUND ||
             bind_runtime_state_ == BindState::RESTORED_BOUND) {
    bind_runtime_state_ = BindState::BOUND;
  }
  refreshModeBlockReason();
}

bool App::sendBindRequest(const String& vehicle_id, String& error_out) {
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "bind_req";
  doc["mid"] = String("tx-bind-") + String(millis());
  doc["ts"] = millis();
  doc["tx"] = transmitter_id_;
  doc["vid"] = vehicle_id;
  doc["nid"] = findFleetEntry(vehicle_id) ? findFleetEntry(vehicle_id)->node_id : "";
  doc["epoch"] = bind_epoch_ > 0 ? bind_epoch_ : millis();
  if (!enqueueJson(doc, "bind_req", MsgPriority::PRIORITY_HIGH, true)) {
    error_out = "bind_req_send_failed";
    return false;
  }
  bind_request_ms_ = millis();
  bind_runtime_state_ = BindState::BIND_REQUESTED;
  return true;
}

bool App::sendUnbindRequest(String& error_out) {
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = "unbind_req";
  doc["mid"] = String("tx-unbind-") + String(millis());
  doc["ts"] = millis();
  doc["tx"] = transmitter_id_;
  doc["vid"] = bound_vehicle_id_;
  doc["tref"] = bind_token_ref_;
  if (!enqueueJson(doc, "unbind_req", MsgPriority::PRIORITY_HIGH, true)) {
    error_out = "unbind_req_send_failed";
    return false;
  }
  return true;
}

void App::handleBindAck(JsonDocument& doc) {
  const bool ok = doc["ok"] | false;
  const char* reason = doc["reason"] | "";
  const String vid = doc["vid"] | "";
  if (!ok) {
    bind_runtime_state_ = BindState::FAILED;
    bind_last_error_ = reason[0] ? reason : "bind_rejected";
    logger_.warn("bind", bind_last_error_.c_str());
    return;
  }
  if (vid.length() > 0 && bound_vehicle_id_.length() > 0 && vid != bound_vehicle_id_) {
    bind_runtime_state_ = BindState::FAILED;
    bind_last_error_ = "bind_vehicle_mismatch";
    return;
  }
  const char* token = doc["token"] | "";
  if (token[0]) bind_token_ = token;
  bind_epoch_ = doc["epoch"] | doc["bind_epoch"] | bind_epoch_;
  if (bind_token_.length() == 0 && persisted_bind_) bind_token_ = tx_bind_record_.bind_token;
  persistentBindMakeTokenRef(bind_token_.c_str(), tx_bind_record_.token_ref,
                             sizeof(tx_bind_record_.token_ref));
  bind_token_ref_ = tx_bind_record_.token_ref;
  bound_ = true;
  persisted_bind_ = true;
  bound_at_ms_ = millis();
  if (reason && (strcmp(reason, "already_bound_same_tx") == 0 ||
                 strcmp(reason, "already_bound_restored") == 0)) {
    bind_runtime_state_ = BindState::RESTORED_BOUND;
  } else {
    bind_runtime_state_ = BindState::BOUND;
  }
  bind_last_error_ = "";
  savePersistentBind("");
  logger_.info("bind", "bind_ack_ok");
  refreshModeBlockReason();
}

void App::handleUnbindAck(JsonDocument& doc) {
  if (!(doc["ok"] | false)) return;
  bound_ = false;
  persisted_bind_ = false;
  bound_vehicle_id_ = "";
  bound_node_id_ = "";
  bind_token_ = "";
  bind_token_ref_ = "";
  bind_epoch_ = 0;
  bind_runtime_state_ = BindState::UNBOUND;
  bind_last_error_ = "";
  tx_bind_storage_.clear();
  manual_enabled_ = false;
  logger_.info("bind", "unbind_ack_ok");
  refreshModeBlockReason();
}

bool App::waitForBindAck(const unsigned long timeout_ms, String& error_out) {
  const unsigned long deadline = millis() + timeout_ms;
  BindState start = bind_runtime_state_;
  while (millis() < deadline) {
    lora_.update();
  processLoopbackTxQueue();
  processTxQueue();
  processAckTimeouts();
    if (bind_runtime_state_ == BindState::BOUND ||
        bind_runtime_state_ == BindState::RESTORED_BOUND)
      return true;
    if (bind_runtime_state_ == BindState::FAILED) {
      error_out = bind_last_error_.length() > 0 ? bind_last_error_ : "bind_failed";
      return false;
    }
    if (bind_runtime_state_ != BindState::BIND_REQUESTED &&
        bind_runtime_state_ != start && isBindActive())
      return true;
    delay(5);
  }
  error_out = "bind_ack_timeout";
  bind_runtime_state_ = BindState::FAILED;
  bind_last_error_ = error_out;
  return false;
}

bool App::bindVehicle(const String& vehicle_id, String& error_out) {
  if (!findFleetEntry(vehicle_id)) {
    error_out = "vehicle not in fleet registry";
    return false;
  }
  if (!isVehicleOnline(vehicle_id)) {
    error_out = "vehicle offline";
    return false;
  }
  selected_vehicle_id_ = vehicle_id;

  if (persisted_bind_ && bound_vehicle_id_ == vehicle_id && bind_token_.length() > 0) {
    if (isBindActive()) {
      error_out = "";
      return true;
    }
    const FleetEntry* e = findFleetEntry(vehicle_id);
    if (e) {
      JsonDocument hb;
      hb["bind"] = true;
      hb["btx"] = transmitter_id_;
      hb["bep"] = bind_epoch_;
      updateBindFromVehicleHeartbeat(vehicle_id, e->node_id, hb.as<JsonObjectConst>());
      if (isBindActive()) return true;
    }
    if (sendBindRequest(vehicle_id, error_out)) {
      return waitForBindAck(3000, error_out);
    }
    return false;
  }

  if (persisted_bind_ && bound_vehicle_id_.length() > 0 && bound_vehicle_id_ != vehicle_id) {
    error_out = "unbind_required_first";
    return false;
  }

  bound_vehicle_id_ = vehicle_id;
  bound_node_id_ = findFleetEntry(vehicle_id)->node_id;
  if (!sendBindRequest(vehicle_id, error_out)) return false;
  if (!waitForBindAck(3000, error_out)) return false;
  selected_vehicle_id_ = vehicle_id;
  refreshModeBlockReason();
  logger_.info("bind", "bind_success");
  return true;
}

void App::unbind() {
  String err;
  if (persisted_bind_ && bound_vehicle_id_.length() > 0) sendUnbindRequest(err);
  bound_ = false;
  persisted_bind_ = false;
  bound_vehicle_id_ = "";
  bound_node_id_ = "";
  bind_token_ = "";
  bind_token_ref_ = "";
  bind_epoch_ = 0;
  bind_runtime_state_ = BindState::UNBOUND;
  bind_last_error_ = "";
  manual_enabled_ = false;
  tx_bind_storage_.clear();
  refreshModeBlockReason();
  logger_.info("bind", "unbound");
}

bool App::clearLocalBind(String& error_out) {
  (void)error_out;
  bound_ = false;
  persisted_bind_ = false;
  bound_vehicle_id_ = "";
  bound_node_id_ = "";
  bind_token_ = "";
  bind_token_ref_ = "";
  bind_epoch_ = 0;
  bind_runtime_state_ = BindState::UNBOUND;
  bind_last_error_ = "tx_local_cleared";
  manual_enabled_ = false;
  tx_bind_storage_.clear();
  refreshModeBlockReason();
  logger_.warn("bind", "tx_local_bind_cleared");
  return true;
}

String App::manualControlBlockReason() const {
  if (safe_mode_) return "safe_mode";
  if (range_test_.running) return "range_test_active";
  if (mode_.operationMode() != OperationMode::DIRECT_SINGLE) return "not_in_direct_single";
  if (selected_vehicle_id_.length() == 0) return "no_selected_vehicle";
  if (!isVehicleOnline(selected_vehicle_id_)) return "selected_vehicle_offline";
  if (!bindRequirementMet()) return "bind_required";
  if (!pult_.isConnected()) return "pult_not_connected";
  if (!pult_.hasFreshInput(millis())) return "pult_input_stale";
  if (failsafe_vehicle_lost_) return "vehicle_lost";
  if (!manual_enabled_) return "manual_control_disabled";
  return "";
}

bool App::enableManualControl(String& error_out) {
  if (pultFeatureFrozen() || !kPultControlRuntimeEnabled) {
    error_out = "pult_feature_frozen";
    return false;
  }
  if (mode_.operationMode() != OperationMode::DIRECT_SINGLE) {
    error_out = "switch to DIRECT_SINGLE mode first";
    return false;
  }
  if (!pult_.hasFreshInput(millis())) {
    error_out = "pult_input_stale";
    return false;
  }
  const String reason = manualControlBlockReason();
  if (reason.length() > 0 && reason != "manual_control_disabled") {
    error_out = reason;
    return false;
  }
  if (!directPultControlAllowed()) {
    error_out = currentBlockReason().length() > 0 ? currentBlockReason() : "control blocked";
    return false;
  }
  manual_enabled_ = true;
  logger_.info("control", "manual_control_enabled");
  return true;
}

void App::disableManualControl() {
  manual_enabled_ = false;
  logger_.info("control", "manual_control_disabled");
}

bool App::sendManualControl(const int throttle, const int steering, String& error_out) {
  return sendManualControlInternal(throttle, steering, error_out, false);
}

bool App::localJoystickFailoverAllowed() const {
  if (!kLocalJoystickFailoverEnabled) return false;
  if (nsu_connected_) return false;
  if (safe_mode_) return false;
  if (range_test_.running) return false;
  return true;
}

void App::processLocalJoystickFailoverWatchdog() {
  if (!kLocalJoystickFailoverEnabled) return;
  // Station came online → hard-stop local failover.
  if (nsu_connected_ && !nsu_connected_prev_ && local_joystick_session_) {
    String err;
    stopLocalJoystickControl("nsu_station_connected", err);
    logger_.warn("local_joy", "failover stopped: NSU connected");
  }
  if (local_joystick_session_ && last_local_joystick_ms_ > 0 &&
      (millis() - last_local_joystick_ms_) > kManualControlTimeoutMs) {
    String err;
    stopLocalJoystickControl("local_joystick_stale", err);
  }
}

void App::getLocalJoystickStatusJson(JsonDocument& doc) const {
  doc.clear();
  doc["schema_version"] = 1;
  doc["feature"] = "local_joystick_failover";
  doc["enabled"] = kLocalJoystickFailoverEnabled;
  doc["nsu_connected"] = nsu_connected_;
  doc["local_control_allowed"] = localJoystickFailoverAllowed();
  doc["session_active"] = local_joystick_session_;
  doc["input_path"] = "browser_gamepad_api_bt_or_usb";
  doc["device_bt_host"] = false;
  doc["device_bt_host_note"] =
      "ESP32 onboard BT host not used; pair Xbox to PC, use TX Web UI Gamepad API";
  doc["selected_vehicle_id"] = selected_vehicle_id_;
  doc["bound_vehicle_id"] = bound_vehicle_id_;
  doc["target_vehicle_id"] = controlTargetVehicleId();
  doc["target_online"] =
      controlTargetVehicleId().length() > 0 && isVehicleOnline(controlTargetVehicleId());
  doc["safe_mode"] = safe_mode_;
  doc["range_test"] = range_test_.running;
  doc["deadman_required"] = true;
  doc["control_scale"] = "throttle/steering -1000..1000";
  if (nsu_connected_) {
    doc["reason"] = "NSU station active — local joystick control disabled";
  } else if (!kLocalJoystickFailoverEnabled) {
    doc["reason"] = "feature disabled";
  } else if (safe_mode_) {
    doc["reason"] = "safe_mode";
  } else if (range_test_.running) {
    doc["reason"] = "range_test_active";
  } else {
    doc["reason"] = "Local failover ready. Hold deadman (LB). Commands go to vehicle over LoRa.";
  }
}

bool App::sendLocalJoystickMc_(const int throttle, const int steering, const bool deadman,
                               String& error_out) {
  if (!localJoystickFailoverAllowed()) {
    error_out = nsu_connected_ ? "nsu_connected" : "local_failover_blocked";
    return false;
  }
  if (!deadman) {
    error_out = "deadman_required";
    return false;
  }
  if (millis() - last_manual_send_ms_ < kManualControlMinIntervalMs) {
    error_out = "rate limited";
    return false;
  }
  String target = controlTargetVehicleId();
  if (target.length() == 0) {
    // Auto-pick first online fleet vehicle for failover convenience.
    for (int i = 0; i < fleet_count_; ++i) {
      if (isVehicleOnline(fleet_[i].vehicle_id)) {
        target = fleet_[i].vehicle_id;
        break;
      }
    }
  }
  if (target.length() == 0) {
    error_out = "no target vehicle";
    return false;
  }
  manual_throttle_ = clampControl(throttle);
  manual_steering_ = clampControl(steering);
  JsonDocument mc;
  mc["v"] = 1;
  mc["t"] = "mc";
  mc["mid"] = String("tx-lj-") + String(millis());
  mc["ts"] = millis();
  mc["tx"] = transmitter_id_;
  mc["to"] = target;
  mc["thr"] = manual_throttle_;
  mc["str"] = manual_steering_;
  mc["mode"] = "manual";
  mc["src"] = "local_joystick_failover";
  mc["deadman"] = true;
  if (bound_ && bind_token_ref_.length() > 0) {
    mc["token_ref"] = bind_token_ref_;
  } else if (bound_) {
    mc["token_ref"] = bound_vehicle_id_;
  } else if (kAllowUnboundDirectSingleMock) {
    mc["bench"] = true;
  }
  if (!enqueueJson(mc, "mc", MsgPriority::PRIORITY_HIGH, false)) {
    error_out = "send failed";
    return false;
  }
  last_manual_send_ms_ = millis();
  last_local_joystick_ms_ = millis();
  local_joystick_session_ = true;
  ++manual_sent_count_;
  return true;
}

bool App::sendLocalJoystickControl(const int throttle, const int steering, const bool deadman,
                                   String& error_out) {
  return sendLocalJoystickMc_(throttle, steering, deadman, error_out);
}

bool App::stopLocalJoystickControl(const char* reason, String& error_out) {
  local_joystick_session_ = false;
  last_local_joystick_ms_ = 0;
  manual_throttle_ = manual_steering_ = 0;
  const String target = controlTargetVehicleId().length() > 0 ? controlTargetVehicleId()
                                                             : selected_vehicle_id_;
  if (target.length() == 0) {
    // Still clear session even if no target.
    error_out = "";
    return true;
  }
  JsonDocument stop;
  stop["v"] = 1;
  stop["t"] = "stop";
  stop["mid"] = String("tx-lj-stop-") + String(millis());
  stop["ts"] = millis();
  stop["tx"] = transmitter_id_;
  stop["to"] = target;
  stop["reason"] = reason ? reason : "local_joystick_stop";
  stop["src"] = "local_joystick_failover";
  if (!enqueueJson(stop, "stop", MsgPriority::PRIORITY_CRITICAL, true)) {
    error_out = "stop send failed";
    return false;
  }
  ++stop_sent_count_;
  error_out = "";
  return true;
}

bool App::sendManualControlInternal(const int throttle, const int steering, String& error_out,
                                     const bool from_pult) {
  if (!kPultControlRuntimeEnabled) {
    error_out = "control_runtime_disabled";
    return false;
  }
  if (from_pult && !pult_.hasFreshInput(millis())) {
    error_out = "pult_input_stale";
    ++manual_dropped_count_;
    return false;
  }
  String reason = manualControlBlockReason();
  if (from_pult && reason == "manual_control_disabled") reason = "";
  if (reason.length() > 0) {
    error_out = reason;
    ++manual_dropped_count_;
    return false;
  }
  if (millis() - last_manual_send_ms_ < kManualControlMinIntervalMs) {
    error_out = "rate limited";
    ++manual_dropped_count_;
    return false;
  }
  const String target = controlTargetVehicleId();
  if (target.length() == 0) {
    error_out = "no target vehicle";
    ++manual_dropped_count_;
    return false;
  }
  manual_throttle_ = clampControl(throttle);
  manual_steering_ = clampControl(steering);
  JsonDocument mc;
  mc["v"] = 1;
  mc["t"] = "mc";
  mc["mid"] = String("tx-mc-") + String(millis());
  mc["ts"] = millis();
  mc["tx"] = transmitter_id_;
  mc["to"] = target;
  mc["thr"] = manual_throttle_;
  mc["str"] = manual_steering_;
  mc["mode"] = "manual";
  if (bound_ && bind_token_ref_.length() > 0) {
    mc["token_ref"] = bind_token_ref_;
  } else if (bound_) {
    mc["token_ref"] = bound_vehicle_id_;
  } else if (kAllowUnboundDirectSingleMock) {
    mc["bench"] = true;
  }
  if (!enqueueJson(mc, "mc", MsgPriority::PRIORITY_HIGH, false)) {
    error_out = "send failed";
    ++manual_dropped_count_;
    return false;
  }
  last_manual_send_ms_ = millis();
  ++manual_sent_count_;
  return true;
}

bool App::sendStopControl(const char* reason, String& error_out) {
  const String target = bound_ ? bound_vehicle_id_ : selected_vehicle_id_;
  if (target.length() == 0) {
    error_out = "no target vehicle";
    return false;
  }
  JsonDocument stop;
  const String mid = String("tx-stop-") + String(millis());
  stop["v"] = 1;
  stop["t"] = "stop";
  stop["mid"] = mid;
  stop["ts"] = millis();
  stop["tx"] = transmitter_id_;
  stop["to"] = target;
  stop["reason"] = reason ? reason : "operator";
  manual_throttle_ = manual_steering_ = 0;
  manual_enabled_ = false;
  stop_ack_status_ = "pending";
  if (!enqueueJson(stop, "stop", MsgPriority::PRIORITY_CRITICAL, true)) {
    error_out = "send failed";
    stop_ack_status_ = "failed";
    return false;
  }
  ++stop_sent_count_;
  last_stop_reason_ = reason ? reason : "operator";
  logger_.warn("control", "stop_control_sent");
  return true;
}

bool App::startRangeTest(String& error_out) {
  if (safe_mode_) {
    error_out = "safe_mode";
    return false;
  }
  if (!link_manager_.activeLinkSupportsRangeTest(error_out)) return false;
  if (manual_enabled_) {
    disableManualControl();
    String stop_err;
    sendStopControl("range_test", stop_err);
  }
  range_test_.running = true;
  range_test_.started_ms = millis();
  refreshModeBlockReason();
  logger_.info("range", "range_test_started");
  return true;
}

void App::stopRangeTest() {
  if (range_test_.running) logger_.info("range", "range_test_stopped");
  range_test_.running = false;
  refreshModeBlockReason();
}

void App::resetRangeTest() {
  range_test_ = RangeTestState{};
  refreshModeBlockReason();
}

void App::updateIndicators() {
  if (protocol_.connected) {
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
  st.link_ok = protocol_.connected;
  st.rssi = lora_.lastRssi();
  st.snr = lora_.lastSnr();
  st.tx_count = lora_.txCount();
  st.rx_count = lora_.rxCount();
  st.ap_active = ap_active_;
  st.ap_clients = ap_active_ ? WiFi.softAPgetStationNum() : 0;
  st.ap_auto_stop_enabled = ap_auto_stop_timeout_ms_ > 0;
  st.ap_auto_stop_remaining_ms = ap_active_ ? getAccessPointAutoStopRemainingMs() : 0;
  st.ap_uptime_ms = getAccessPointUptimeMs();
  st.safe_mode = safe_mode_;
  st.fleet_count = countOnlineFleet();
  st.mode = operationModeToString(mode_.operationMode());
  st.oled_page = display_page_;
  st.link_health = protocol_.link_health_score;
  st.manual_control_enabled = manual_enabled_;
  st.bound_vehicle = selected_vehicle_id_.length() > 0 ? selected_vehicle_id_.c_str()
                                                        : bound_vehicle_id_.c_str();
  st.range_test_running = range_test_.running;
  st.range_delivery_percent = range_test_.delivery_percent;
  st.range_lost = range_test_.lost;
  st.ap_ssid = buildApSsid().c_str();
  st.safe_screen = safe_mode_;
  const PultInputStatus pult_st = pult_.getInputStatus(millis());
  st.pult_connected = pult_st.connected;
  st.active_pult_driver = pult_.activeDriverName();
  st.pult_interface = pult_st.interface_name;
  st.pult_report_count = pult_st.report_count;
  st.detection_phase_only = kPultDetectionPhaseOnly;
  st.pult_ctrl_locked = kPultDetectionPhaseOnly || !kPultControlRuntimeEnabled;
  st.usb_host_available = usbHidPultCompiled() && pult_.isDriverAvailable("usb_hid");
  st.vbus_known = pult_st.vbus_known;
  st.vbus_present = pult_st.vbus_present;
  st.usb_status = pult_.usbStatusLine();
  st.pult_feature_frozen = pultFeatureFrozen();
  st.nsu_connected = nsu_connected_;
  st.nsu_usb_recent_rx = nsu_uplink_.hadRecentRx();
  st.nsu_usb_error = nsu_uplink_.hadRecentError();
  st.nsu_route_ok = last_nsu_route_ok_ms_ > 0 && (millis() - last_nsu_route_ok_ms_) < 2000;
  st.active_link_name = link_manager_.activeLinkName();
  st.link_policy_mode = linkPolicyModeToString(link_manager_.policyMode());
  LinkMetrics lm;
  if (LinkDriver* d = link_manager_.findDriver(link_manager_.activeLinkName())) {
    d->refreshMetrics(lm);
    st.active_link_health = link_manager_.computeHealthScore(lm);
  }
  st.bind_ok = isBindActive();
  st.bind_status = bindStateToString(computeBindState());
  st.peers_live = countLivePeers();
  st.peers_known = fleet_count_;
  st.fleet_count = st.peers_live;
  // Short Russian/Latin reason for OLED when peers_live==0 (static buffer).
  static char zero_reason_buf[48];
  zero_reason_buf[0] = 0;
  st.last_peer_packet_type = "";
  if (st.peers_live == 0) {
    const bool lora_rx_recent =
        protocol_.last_seen_ms > 0 && (millis() - protocol_.last_seen_ms) <= kLinkStaleTtlMs;
    if (!nsu_connected_ && fleet_count_ == 0 && !lora_rx_recent)
      strncpy(zero_reason_buf, "USB+LoRa net", sizeof(zero_reason_buf) - 1);
    else if (!nsu_connected_)
      strncpy(zero_reason_buf, "USB net", sizeof(zero_reason_buf) - 1);
    else if (fleet_count_ == 0 && lora_rx_recent)
      strncpy(zero_reason_buf, "RX bez UID", sizeof(zero_reason_buf) - 1);
    else if (fleet_count_ == 0)
      strncpy(zero_reason_buf, "Net LoRa peer", sizeof(zero_reason_buf) - 1);
    else
      strncpy(zero_reason_buf, "Peer offline", sizeof(zero_reason_buf) - 1);
  } else {
    for (int i = 0; i < fleet_count_; ++i) {
      if (fleet_[i].last_packet_type.length() > 0) {
        st.last_peer_packet_type = fleet_[i].last_packet_type.c_str();
        break;
      }
    }
  }
  st.connections_zero_reason_short = zero_reason_buf;
  st.mc_throttle = manual_enabled_ ? pult_.throttle() : manual_throttle_;
  st.mc_steering = manual_enabled_ ? pult_.steering() : manual_steering_;
  if (button_.isPressed()) {
    st.hint = button_.pressDurationMs() >= kButtonLongPressMs ? "AP toggled" : "Hold 5s for AP";
  } else if (!ap_active_) {
    st.hint = "5s: AP";
  } else {
    st.hint = "";
  }
  display_.showStatus(st);
}

void App::getModeJson(JsonDocument& doc) const {
  doc["ok"] = true;
  doc["operation_mode"] = operationModeToString(mode_.operationMode());
  doc["operation_mode_label"] = operationModeLabel(mode_.operationMode());
  doc["service_ap_active"] = ap_active_;
  doc["safe_mode"] = safe_mode_;
  doc["range_test_active"] = range_test_.running;
  doc["gateway_enabled"] = gatewayEnabled();
  doc["direct_single_enabled"] = directSingleEnabled();
  doc["manual_control_enabled"] = manual_enabled_;
  doc["control_owner"] = controlOwnerToString(computeControlOwner());
  doc["selected_vehicle_id"] = selected_vehicle_id_;
  doc["bind_state"] = bindStateToString(computeBindState());
  doc["pult_connected"] = pult_.isConnected();
  doc["pult_fresh"] = pult_.hasFreshInput(millis());
  doc["active_pult_driver"] = pult_.activeDriverName();
  doc["nsu_connected"] = nsu_connected_;
  doc["pult_status"] = "development";
  doc["pult_control_allowed"] = false;
  doc["block_reason"] = currentBlockReason().length() > 0 ? currentBlockReason() : "none";
  doc["last_mode_change_ms"] = mode_.lastChangeMs();
  doc["last_mode_change_error"] = mode_.lastError();
  doc["ap_active"] = ap_active_;
  doc["pult_feature_frozen"] = pultFeatureFrozen();
  doc["direct_single_control_enabled"] = kDirectSingleControlEnabled && !pultFeatureFrozen();
  if (pultFeatureFrozen()) appendPultFrozenDoc(doc);
}

void App::getControlRoutingJson(JsonDocument& doc) const {
  const ControlOwner owner = computeControlOwner();
  doc["control_owner"] = controlOwnerToString(owner);
  doc["gateway_accepts_nsu_commands"] = nsuControlAllowed();
  doc["direct_pult_accepts_input"] = directPultControlAllowed();
  doc["selected_vehicle_id"] = selected_vehicle_id_;
  doc["fleet_routing_enabled"] = gatewayEnabled();
  doc["swarm_routing_enabled"] = gatewayEnabled();
  doc["manual_control_allowed"] = manualControlAllowed();
  const String block = currentBlockReason();
  doc["block_reason"] = block.length() > 0 ? block : "none";
  if (mode_.operationMode() == OperationMode::DIRECT_SINGLE && !nsuControlAllowed()) {
    doc["nsu_control_status"] = "blocked: DIRECT_SINGLE active";
  } else if (nsuControlAllowed()) {
    doc["nsu_control_status"] = "allowed";
  } else {
    doc["nsu_control_status"] = "blocked";
  }
}

void App::getLinkHistoryJson(JsonDocument& doc) const { link_history_.toJson(doc); }

void App::getRangeTestJson(JsonDocument& doc) const {
  doc["range_test_active"] = range_test_.running;
  doc["range_test_running"] = range_test_.running;
  doc["sent"] = range_test_.sent;
  doc["received"] = range_test_.received;
  doc["lost"] = range_test_.lost;
  doc["delivery_percent"] = range_test_.delivery_percent;
  doc["last_rssi"] = range_test_.last_rssi;
  doc["last_snr"] = range_test_.last_snr;
  doc["best_rssi"] = range_test_.best_rssi;
  doc["worst_rssi"] = range_test_.worst_rssi;
  doc["best_snr"] = range_test_.best_snr;
  doc["worst_snr"] = range_test_.worst_snr;
  doc["test_duration_sec"] = range_test_.started_ms > 0 ? (millis() - range_test_.started_ms) / 1000 : 0;
  doc["link"] = link_manager_.activeLinkName();
  LinkMetrics lm;
  if (LinkDriver* d = link_manager_.findDriver(link_manager_.activeLinkName())) {
    d->refreshMetrics(lm);
    doc["link_health"] = link_manager_.computeHealthScore(lm);
  }
}

void App::getLinksJson(JsonDocument& doc) const {
  link_manager_.appendLinksSnapshot(doc);
  // Merge peers into existing snapshot — do NOT clear via to<JsonObject>().
  appendPeerConnectionsJson(doc.as<JsonObject>());
}

bool App::setLinkPolicy(const JsonObjectConst& body, JsonDocument& out, String& err) {
  const LinkPolicyMode mode = linkPolicyModeFromString(body["mode"] | "AUTO");
  const String primary = body["primary"] | link_manager_.primaryLinkName();
  const String backup = body["backup"] | link_manager_.backupLinkName();
  if (!link_manager_.setPolicy(mode, primary, backup, err)) return false;
  link_manager_.appendLinksSnapshot(out);
  return true;
}

bool App::setLinkConfig(const JsonObjectConst& body, JsonDocument& out, String& err) {
  const String link = body["link"] | "";
  JsonObject applied = out["applied"].to<JsonObject>();
  if (!link_manager_.setConfig(link, body, applied, err)) return false;
  out["link"] = link;
  out["ok"] = true;
  return true;
}

void App::getLinkManagerHistoryJson(const String& link_name, JsonDocument& doc) const {
  link_manager_.appendLinkHistoryJson(link_name, doc);
}

void App::resetLinkStats(const String& link_name) { link_manager_.resetStats(link_name); }

void App::getSystemStatusJson(JsonDocument& doc) const {
  doc["firmware_version"] = kFirmwareVersion;
  doc["role"] = kRole;
  doc["operation_mode"] = operationModeToString(mode_.operationMode());
  doc["ap_active"] = ap_active_;
  doc["service_ap_active"] = ap_active_;
  doc["ap_ssid"] = buildApSsid();
  doc["safe_mode"] = safe_mode_;
  doc["range_test_active"] = range_test_.running;
  doc["mock_only"] = true;
  doc["m19_loopback_enabled"] = kM19LoopbackEnabled;
  doc["physical_output_enabled"] = false;
  if (kM19LoopbackEnabled) {
    doc["m19_loopback_banner"] = kM19LoopbackUiBanner;
    doc["loopback_admitted_count"] = loopback_tx_queue_.admitted_count;
    doc["loopback_routed_count"] = loopback_tx_queue_.routed_count;
    doc["loopback_drop_queue_full"] = loopback_tx_queue_.drop_queue_full;
    doc["loopback_drop_seq_superseded"] = loopback_tx_queue_.drop_seq_superseded;
    doc["loopback_last_drop_reason"] = loopback_tx_queue_.last_drop_reason;
    doc["loopback_queue_depth"] = static_cast<int>(loopback_tx_queue_.length());
    doc["usb_loopback_rx_count"] = usb_loopback_rx_count_;
    doc["radio_loopback_sent_count"] = radio_loopback_sent_count_;
    doc["radio_rx_loopback_echo_count"] = radio_rx_loopback_echo_count_;
    doc["usb_forward_loopback_echo_count"] = usb_forward_loopback_echo_count_;
    doc["last_trace_id"] = last_loopback_trace_id_;
  }
  doc["uptime_ms"] = millis() - boot_ms_;
  doc["fleet_online_count"] = countOnlineFleet();
  doc["failsafe_vehicle_lost"] = failsafe_vehicle_lost_;
  doc["rx_count"] = lora_.rxCount();
  doc["tx_count"] = lora_.txCount();
  doc["parse_errors"] = protocol_.parse_errors + dropped_parse_error_count_;
  doc["dropped_packet_too_large"] =
      protocol_.dropped_oversized_tx_count + protocol_.oversized_rx_count;
  doc["dropped_route_unknown"] = dropped_unknown_kind_count_ + dropped_wrong_peer_count_;
  doc["dropped_queue_full"] = dropped_queue_full_count_ + tx_queue_.queue_overflow_count;
  doc["last_drop_reason"] = loopback_tx_queue_.last_drop_reason;
  const FleetEntry* newest_peer = nullptr;
  for (int i = 0; i < fleet_count_; ++i) {
    if (!newest_peer || fleet_[i].last_seen_ms > newest_peer->last_seen_ms) {
      newest_peer = &fleet_[i];
    }
  }
  doc["last_packet_kind"] = newest_peer ? newest_peer->last_packet_type : "";
  doc["last_packet_age_ms"] =
      newest_peer && newest_peer->last_seen_ms > 0 ? millis() - newest_peer->last_seen_ms : 0;
  JsonDocument loraDoc;
  lora_.getStatusJson(loraDoc);
  doc["lora"].set(loraDoc);
  JsonDocument protoDoc;
  protocol_.toJson(protoDoc);
  doc["protocol"].set(protoDoc);
  JsonDocument modeDoc;
  getModeJson(modeDoc);
  doc["mode"].set(modeDoc);
  JsonDocument linksDoc;
  getLinksJson(linksDoc);
  doc["links"].set(linksDoc);
}

void App::getFleetJson(JsonDocument& doc) const {
  JsonArray vehicles = doc["vehicles"].to<JsonArray>();
  int online = 0;
  for (int i = 0; i < fleet_count_; ++i) {
    const FleetEntry& e = fleet_[i];
    const LinkPresenceState st = computeLinkPresence(e.last_seen_ms, millis());
    const bool on = linkPresenceIsConnected(st);
    if (on) ++online;
    JsonObject v = vehicles.add<JsonObject>();
    v["hardware_uid"] = e.hardware_uid;
    v["vehicle_id"] = e.vehicle_id.length() > 0 ? e.vehicle_id : e.hardware_uid;
    v["node_id"] = e.node_id;
    v["online"] = on;
    v["link_state"] = linkPresenceToString(st);
    v["last_seen_age_ms"] = e.last_seen_ms > 0 ? millis() - e.last_seen_ms : 0;
    v["rssi_last"] = e.rssi_last;
    v["snr_last"] = e.snr_last;
    v["heartbeat_count"] = e.heartbeat_count;
    v["link_health_score"] = e.link_health_score;
    v["passport_seen"] = e.passport_seen;
    v["identity_seen"] = e.identity_seen;
    v["bound"] = bound_ && (bound_vehicle_id_ == e.vehicle_id || bound_vehicle_id_ == e.hardware_uid);
    v["selected"] = selected_vehicle_id_ == e.vehicle_id || selected_vehicle_id_ == e.hardware_uid;
  }
  doc["online_count"] = online;
  doc["peers_live"] = online;
  doc["peers_known"] = fleet_count_;
  doc["selected_vehicle_id"] = selected_vehicle_id_;
  doc["usb_nsu_connected"] = nsu_connected_;
}

void App::getProtocolJson(JsonDocument& doc) const {
  doc["name"] = "json_lines_v0.3";
  doc["max_lora_packet_bytes"] = kMaxLoraPacketBytes;
  JsonDocument stateDoc;
  protocol_.toJson(stateDoc);
  doc["state"].set(stateDoc);
  JsonDocument ackDoc;
  ack_.toJson(ackDoc);
  doc["ack"].set(ackDoc);
  doc["queue_len"] = tx_queue_.length();
  doc["duplicate_count"] = dedupe_.duplicate_count;
  doc["tx_rate_limit_count"] = tx_queue_.tx_rate_limit_count;
  appendControlDiagnostics(doc);
}

void App::getBindJson(JsonDocument& doc) const {
  doc["bound"] = isBindActive() || bound_;
  doc["persisted"] = persisted_bind_;
  doc["bind_state"] = bindStateToString(computeBindState());
  doc["state"] = bindStateToString(computeBindState());
  doc["target_vehicle_id"] = bound_vehicle_id_;
  doc["selected_vehicle_id"] = selected_vehicle_id_;
  doc["target_node_id"] = bound_node_id_;
  doc["bound_tx_id"] = transmitter_id_;
  doc["bind_epoch"] = bind_epoch_;
  doc["token_status"] = bind_token_.length() > 0 ? "stored" : "missing";
  doc["token_ref"] = bind_token_ref_;
  doc["last_seen_ms"] = last_bind_hb_ms_;
  doc["last_error"] = bind_last_error_;
  doc["requires_rebind"] =
      bind_runtime_state_ == BindState::FAILED ||
      (persisted_bind_ && bind_token_.length() == 0);
  doc["vehicle_online"] = bound_vehicle_id_.length() > 0 && isVehicleOnline(bound_vehicle_id_);
  doc["manual_control_block_reason"] = manualControlBlockReason();
  doc["block_reason"] = currentBlockReason();
  doc["bind_saved"] = persisted_bind_;
}

void App::getManualControlJson(JsonDocument& doc) const {
  doc["enabled"] = manual_enabled_;
  doc["mock_only"] = true;
  doc["target_vehicle_id"] = bound_vehicle_id_;
  doc["selected_vehicle_id"] = selected_vehicle_id_;
  doc["throttle"] = manual_throttle_;
  doc["steering"] = manual_steering_;
  doc["sent_count"] = manual_sent_count_;
  doc["dropped_count"] = manual_dropped_count_;
  doc["stop_ack_status"] = stop_ack_status_;
  doc["block_reason"] = manualControlBlockReason();
  doc["control_owner"] = controlOwnerToString(computeControlOwner());
  appendControlDiagnostics(doc);
  if (pultFeatureFrozen()) appendPultFrozenDoc(doc);
}

void App::getDiagJson(JsonDocument& doc) const {
  doc["firmware_version"] = kFirmwareVersion;
  doc["board"] = "heltec_wifi_lora_32_v3";
  doc["role"] = kRole;
  doc["free_heap"] = ESP.getFreeHeap();
  doc["oled_ok"] = display_.isReady();
  doc["lora_ok"] = lora_.isReady();
  JsonDocument modeDoc;
  getModeJson(modeDoc);
  doc["mode"].set(modeDoc);
  JsonDocument routingDoc;
  getControlRoutingJson(routingDoc);
  doc["control_routing"].set(routingDoc);
  JsonDocument ackDoc;
  ack_.toJson(ackDoc);
  doc["ack"].set(ackDoc);
  doc["queue_len"] = tx_queue_.length();
  doc["duplicate_count"] = dedupe_.duplicate_count;
  appendControlDiagnostics(doc);
  doc["pult_status"] = pultFeatureFrozen() ? "development" : "active";
  doc["pult_feature_frozen"] = pultFeatureFrozen();
  doc["control_allowed"] = false;
  JsonDocument loraDoc;
  lora_.getStatusJson(loraDoc);
  doc["lora"].set(loraDoc);
  JsonDocument linksDoc;
  getLinksJson(linksDoc);
  doc["links"].set(linksDoc);
}

namespace {

LinkCapabilities nrf24StubCaps() {
  LinkCapabilities c;
  c.packet_loss = true;
  c.rtt = true;
  c.tx_power_control = true;
  c.channel_control = true;
  c.air_rate_control = true;
  c.broadcast = true;
  c.unicast = true;
  return c;
}

}  // namespace

void App::initLinkManager() {
  lora_link_driver_.bind(&lora_, &protocol_, &logger_, this, &App::loraLinkSendThunk);
  link_manager_.registerDriver(&lora_link_driver_);

  static LinkStubDriver nrf24("nrf24_stub", "nrf24", "nRF24 development stub", nrf24StubCaps());
  static LinkStubDriver wifi_mesh("wifi_mesh_stub", "wifi_mesh", "Wi-Fi mesh development stub",
                                  LinkCapabilities{});
  static LinkStubDriver future_radio("future_radio_stub", "future_radio",
                                     "Future radio placeholder", LinkCapabilities{});
  link_manager_.registerDriver(&nrf24);
  link_manager_.registerDriver(&wifi_mesh);
  link_manager_.registerDriver(&future_radio);
  link_manager_.begin();
}

bool App::loraLinkSendThunk(void* ctx, const String& line, const char* type_hint, String& err) {
  App* app = static_cast<App*>(ctx);
  JsonDocument doc;
  if (deserializeJson(doc, line)) {
    err = "invalid_json";
    return false;
  }
  return app->enqueueJson(doc, type_hint, MsgPriority::PRIORITY_HIGH, false);
}

void App::initNsuGateway() {
  nsu_uplink_.begin(kUsbSerialNsuEnabled, kUsbProtocolMode, kDebugLogsOnUsbSerial);

  GatewayRouter::Hooks hooks;
  hooks.enqueue_lora = [this](JsonDocument& doc, const char* type, String& err) {
    return gatewayEnqueueFromRouter(doc, type, err);
  };
  hooks.start_range_test = [this](String& err) { return startRangeTest(err); };
  hooks.stop_range_test = [this]() { stopRangeTest(); };
  hooks.reset_range_test = [this]() { resetRangeTest(); };
  hooks.log_warn = [this](const char* src, const char* msg) { logger_.warn(src, msg); };
  hooks.log_info = [this](const char* src, const char* msg) { logger_.info(src, msg); };
  gateway_router_.setHooks(hooks);

  nsu_uplink_.setLineHandler([this](JsonDocument& doc, const String& raw_line) {
    (void)raw_line;
    handleNsuSerialLine(doc);
  });
  nsu_uplink_.setErrorHandler([this](const char* reason, const char* ack_mid) {
    const char* type =
        (reason && (strcmp(reason, "invalid_json") == 0 || strcmp(reason, "oversized_line") == 0))
            ? "protocol_error"
            : "error";
    sendNsuReject(type, ack_mid, reason, false);
  });
}

bool App::gatewayEnqueueFromRouter(JsonDocument& doc, const char* type_hint, String& error_out) {
  if (protocolTypeIs(doc, "raw", "raw_test")) protocol_.onRawTx();
  String link_name;
  if (!link_manager_.resolveLinkForSend(nsu_preferred_link_, link_name, error_out)) {
    if (error_out.length() == 0) error_out = "no_route";
    if (kM19LoopbackEnabled && isLoopbackLoraType(type_hint)) {
      loopback_tx_queue_.noteDrop(error_out.c_str());
    }
    return false;
  }
  if (link_name == "lora_heltec") {
    String lora_line;
    if (serializeJson(doc, lora_line) == 0) {
      error_out = "send_failed";
      return false;
    }
    // M19: keep-latest policy queue, then drain into proven enqueueJson/LoRa path.
    if (kM19LoopbackEnabled && isLoopbackLoraType(type_hint)) {
      JsonObjectConst p = doc["p"].as<JsonObjectConst>();
      const int32_t seq = p.isNull() ? 0 : (p["seq"] | 0);
      const bool is_neutral =
          strcmp(type_hint, kLoraLoopbackNeutral) == 0 || strcmp(type_hint, "lb_neut") == 0 ||
          (!p.isNull() && (p["neutral"] | false));
      const bool is_priority = is_neutral || (!p.isNull() && (p["estop"] | false));
      const String nsu_mid = doc["ack"] | doc["nsu_mid"] | doc["mid"] | "";
      const String vehicle_id = doc["to"] | "";
      String reason;
      String superseded;
      if (!loopback_tx_queue_.admit(lora_line, type_hint, nsu_mid, vehicle_id, seq, is_neutral,
                                    is_priority, reason, &superseded)) {
        error_out = reason.length() > 0 ? reason : "loopback_queue_full";
        return false;
      }
      if (superseded.length() > 0) {
        sendLoopbackUsbStage("gateway_ack", superseded.c_str(), vehicle_id.c_str(), 0, false, false,
                             "seq_superseded");
      }
      // Drain one ready item into the normal LoRa TX path (same as pre-R1 working path).
      LoopbackQueuedItem item;
      if (!loopback_tx_queue_.popReady(item)) {
        error_out = "loopback_queue_empty";
        return false;
      }
      JsonDocument txdoc;
      if (deserializeJson(txdoc, item.line)) {
        error_out = "send_failed";
        return false;
      }
      const MsgPriority pri =
          item.is_priority ? MsgPriority::PRIORITY_CRITICAL : MsgPriority::PRIORITY_HIGH;
      ++usb_loopback_rx_count_;
      ++radio_loopback_queued_count_;
      last_loopback_trace_id_ = item.nsu_mid;
      last_loopback_seq_debug_ = item.seq;
      if (!enqueueJson(txdoc, item.type_hint.c_str(), pri, false)) {
        ++radio_loopback_send_fail_count_;
        error_out = (tx_queue_.last_dropped_reason.length() > 0) ? tx_queue_.last_dropped_reason
                                                                : "rate_limited";
        if (error_out == "queue full") error_out = "queue_full";
        loopback_tx_queue_.noteDrop(error_out.c_str());
        return false;
      }
      // Push on-air ASAP (do not wait for next update tick).
      processTxQueue();
      return true;
    }
    if (protocolTypeIs(doc, "ping", nullptr)) {
      if (!registerNsuPendingPingFromLora(doc, link_name, lora_line)) {
        emitNsuPingDiagnostic("ping_pending_full", doc["nsu_mid"] | "", doc["to"] | "",
                                link_name.c_str(), doc["mid"] | "");
        error_out = "ping_pending_full";
        return false;
      }
    }
    const MsgPriority priority = priorityForType(type_hint);
    if (!enqueueJson(doc, type_hint, priority, requiresAckForType(type_hint))) {
      if (protocolTypeIs(doc, "ping", nullptr)) {
        nsu_ping_correlator_.clear(nsu_ping_correlator_.findByRadioMid(doc["mid"] | ""));
      }
      error_out = (tx_queue_.last_dropped_reason.length() > 0) ? tx_queue_.last_dropped_reason
                                                              : "send_failed";
      if (error_out == "queue full") error_out = "queue_full";
      return false;
    }
    return true;
  }
  String line;
  serializeJson(doc, line);
  const bool ok = link_manager_.sendViaResolvedLink(link_name, line, type_hint, error_out);
  if (protocolTypeIs(doc, "ping", nullptr)) {
    if (ok) {
      registerNsuPendingPingFromLora(doc, link_name, line);
    }
  }
  return ok;
}

void App::emitNsuPingDiagnostic(const char* stage, const char* nsu_mid, const char* vehicle_id,
                                 const char* link, const char* radio_mid) {
  if (!kNsuPingTraceDiagnostics || !kUsbSerialNsuEnabled) return;
  JsonDocument out;
  out["v"] = 1;
  out["src"] = "tx";
  out["dst"] = "nsu";
  out["t"] = "diagnostic";
  out["mid"] = String("diag-ping-") + String(millis());
  out["ts"] = millis();
  JsonObject p = out["p"].to<JsonObject>();
  p["scope"] = "ping_trace";
  p["stage"] = stage;
  if (nsu_mid && nsu_mid[0]) p["nsu_mid"] = nsu_mid;
  if (vehicle_id && vehicle_id[0]) p["vehicle_id"] = vehicle_id;
  if (link && link[0]) p["link"] = link;
  if (radio_mid && radio_mid[0]) p["radio_mid"] = radio_mid;
  nsu_uplink_.sendJsonLine(out);
}

bool App::registerNsuPendingPingFromLora(const JsonDocument& lora_doc, const String& link_name,
                                          const String& lora_line) {
  const String nsu_mid = lora_doc["nsu_mid"] | "";
  const String radio_mid = lora_doc["mid"] | "";
  const String vehicle_id = lora_doc["to"] | "";
  if (nsu_mid.length() == 0 || radio_mid.length() == 0 || lora_line.length() == 0) return false;
  return nsu_ping_correlator_.registerPending(nsu_mid, radio_mid, vehicle_id, link_name, lora_line,
                                               kNsuPingTimeoutMs);
}

void App::noteLoraPingTransmitted(const String& line, const char* type_hint) {
  if (!type_hint || strcmp(type_hint, "ping") != 0) return;
  JsonDocument doc;
  if (deserializeJson(doc, line)) return;
  const char* radio_mid = doc["mid"] | "";
  if (!radio_mid[0]) return;
  NsuPendingPing* pending = nsu_ping_correlator_.findByRadioMid(radio_mid);
  if (!pending) return;
  const unsigned long now = millis();
  const bool first_tx = pending->sent_ms == 0;
  nsu_ping_correlator_.noteTransmitted(pending, now);
  if (first_tx) {
    pending->tx_count = 1;
    emitNsuPingDiagnostic("lora_ping_tx", pending->nsu_mid.c_str(), pending->vehicle_id.c_str(),
                          pending->link.c_str(), pending->radio_mid.c_str());
  }
}

void App::processNsuPingRetries() {
  const unsigned long now = millis();
  for (NsuPendingPing& slot : nsu_ping_correlator_) {
    if (!slot.active || slot.lora_line.length() == 0) continue;
    if (slot.sent_ms == 0) {
      if (transmitNow(slot.lora_line, "ping", MsgPriority::PRIORITY_HIGH, false, slot.radio_mid)) {
        continue;
      }
      continue;
    }
    if (slot.tx_count >= kNsuPingMaxRetries) continue;
    if (now - slot.last_tx_ms < kNsuPingRetryIntervalMs) continue;
    if (now - slot.sent_ms >= slot.timeout_ms) continue;
    String retry_line;
    if (!nsu_ping_correlator_.refreshRetryMid(&slot, retry_line)) continue;
    if (transmitNow(retry_line, "ping", MsgPriority::PRIORITY_HIGH, false, slot.radio_mid)) {
      slot.last_tx_ms = now;
      ++slot.tx_count;
      emitNsuPingDiagnostic("lora_ping_retry", slot.nsu_mid.c_str(), slot.vehicle_id.c_str(),
                            slot.link.c_str(), slot.radio_mid.c_str());
    }
  }
}

bool App::handleNsuPongFromLora(JsonDocument& doc, const int rssi, const float snr) {
  const char* reply_to = doc["reply_to"] | "";
  const char* nsu_mid_echo = doc["nsu_mid"] | "";
  NsuPendingPing* pending = nsu_ping_correlator_.findByRadioMid(reply_to);
  if (!pending && nsu_mid_echo[0]) pending = nsu_ping_correlator_.findByNsuMid(nsu_mid_echo);

  emitNsuPingDiagnostic("lora_pong_rx", nsu_mid_echo[0] ? nsu_mid_echo : (pending ? pending->nsu_mid.c_str() : ""),
                        doc["vid"] | doc["vehicle_id"] | "", pending ? pending->link.c_str() : "",
                        reply_to);

  if (!pending) {
    if (!nsu_mid_echo[0]) {
      emitNsuPingDiagnostic("pong_stale", nsu_mid_echo, doc["vid"] | "", nullptr, reply_to);
      return false;
    }
    const unsigned long now = millis();
    JsonDocument out;
    out["v"] = 1;
    out["src"] = "tx";
    out["dst"] = "nsu";
    out["t"] = "pong";
    out["ack"] = nsu_mid_echo;
    out["ok"] = true;
    out["ts"] = now;
    JsonObject p = out["p"].to<JsonObject>();
    p["vehicle_id"] = doc["vid"] | doc["vehicle_id"] | "BOAT-001";
    p["link"] = "lora_heltec";
    if (reply_to[0]) p["radio_mid"] = reply_to;
    p["rssi"] = rssi;
    p["snr"] = snr;
    emitNsuPingDiagnostic("pong_correlated", nsu_mid_echo, p["vehicle_id"] | "", "lora_heltec",
                          reply_to);
    nsu_uplink_.sendJsonLine(out);
    emitNsuPingDiagnostic("usb_pong_sent", nsu_mid_echo, p["vehicle_id"] | "", "lora_heltec",
                          reply_to);
    return true;
  }

  const unsigned long now = millis();
  const unsigned long rtt_ms =
      pending->sent_ms > 0 && now >= pending->sent_ms ? now - pending->sent_ms : 0;
  if (rtt_ms > 0) link_manager_.notePingRtt("lora_heltec", rtt_ms);

  JsonDocument out;
  out["v"] = 1;
  out["src"] = "tx";
  out["dst"] = "nsu";
  out["t"] = "pong";
  out["ack"] = pending->nsu_mid;
  out["ok"] = true;
  out["ts"] = now;
  JsonObject p = out["p"].to<JsonObject>();
  p["vehicle_id"] = doc["vid"] | doc["vehicle_id"] | pending->vehicle_id;
  p["link"] = pending->link;
  p["radio_mid"] = pending->radio_mid;
  if (rtt_ms > 0) p["rtt_ms"] = rtt_ms;
  p["rssi"] = rssi;
  p["snr"] = snr;

  emitNsuPingDiagnostic("pong_correlated", pending->nsu_mid.c_str(), pending->vehicle_id.c_str(),
                        pending->link.c_str(), pending->radio_mid.c_str());
  nsu_uplink_.sendJsonLine(out);
  emitNsuPingDiagnostic("usb_pong_sent", pending->nsu_mid.c_str(), pending->vehicle_id.c_str(),
                        pending->link.c_str(), pending->radio_mid.c_str());
  nsu_ping_correlator_.clear(pending);
  return true;
}

void App::processNsuPendingPingTimeouts() {
  const unsigned long now = millis();
  for (NsuPendingPing& slot : nsu_ping_correlator_) {
    if (!slot.active) continue;
    if (slot.sent_ms == 0) {
      if (slot.queued_ms > 0 && now - slot.queued_ms >= slot.timeout_ms) {
        JsonDocument out;
        out["v"] = 1;
        out["src"] = "tx";
        out["dst"] = "nsu";
        out["t"] = "error";
        out["ack"] = slot.nsu_mid;
        out["ok"] = false;
        out["reason"] = "ping_timeout";
        out["ts"] = now;
        JsonObject p = out["p"].to<JsonObject>();
        p["vehicle_id"] = slot.vehicle_id;
        p["link"] = slot.link;
        p["radio_mid"] = slot.radio_mid;
        p["note"] = "never_transmitted";
        nsu_uplink_.sendJsonLine(out);
        emitNsuPingDiagnostic("ping_timeout", slot.nsu_mid.c_str(), slot.vehicle_id.c_str(),
                              slot.link.c_str(), slot.radio_mid.c_str());
        nsu_ping_correlator_.clear(&slot);
      }
      continue;
    }
    if (now - slot.sent_ms < slot.timeout_ms) continue;

    JsonDocument out;
    out["v"] = 1;
    out["src"] = "tx";
    out["dst"] = "nsu";
    out["t"] = "error";
    out["ack"] = slot.nsu_mid;
    out["ok"] = false;
    out["reason"] = "ping_timeout";
    out["ts"] = now;
    JsonObject p = out["p"].to<JsonObject>();
    p["vehicle_id"] = slot.vehicle_id;
    p["link"] = slot.link;
    p["radio_mid"] = slot.radio_mid;
    nsu_uplink_.sendJsonLine(out);
    emitNsuPingDiagnostic("ping_timeout", slot.nsu_mid.c_str(), slot.vehicle_id.c_str(),
                          slot.link.c_str(), slot.radio_mid.c_str());
    nsu_ping_correlator_.clear(&slot);
  }
}

void App::fillGatewayHelloPayload(JsonObject p) const {
  p["gateway_id"] = transmitter_id_;
  p["firmware"] = kFirmwareVersion;
  p["contract"] = "nsu_gateway_v1";
  p["role"] = "GATEWAY_NSU";
  JsonObject caps = p["capabilities"].to<JsonObject>();
  caps["links"] = true;
  caps["link_policy"] = true;
  caps["link_config"] = true;
  caps["link_history"] = true;
  caps["ping"] = true;
  caps["range_test"] = true;
  caps["manual_control"] = false;
  caps["m19_loopback"] = kM19LoopbackEnabled;
  caps["physical_output"] = false;
}

void App::fillTxHeartbeatPayload(JsonObject p) const {
  p["tx_id"] = transmitter_id_;
  p["operation_mode"] = operationModeToString(mode_.operationMode());
  p["safe_mode"] = safe_mode_;
  p["range_test_active"] = range_test_.running;
  p["policy_mode"] = linkPolicyModeToString(link_manager_.policyMode());
  p["active_link"] = link_manager_.activeLinkName();
  // Lightweight peer counters + zero-reason on heartbeat (full table via get_links).
  appendPeerConnectionsJson(p);
}

void App::sendGatewayHello(const char* ack_mid, const bool unsolicited) {
  if (!kUsbSerialNsuEnabled) return;
  JsonDocument out;
  out["v"] = 1;
  out["src"] = "tx";
  out["dst"] = "nsu";
  out["t"] = "gateway_hello";
  if (ack_mid && ack_mid[0]) {
    out["ack"] = ack_mid;
  } else if (unsolicited) {
    out["mid"] = String("tx-hello-boot-") + String(++nsu_hello_seq_);
  }
  out["ts"] = millis();
  fillGatewayHelloPayload(out["p"].to<JsonObject>());
  nsu_uplink_.sendJsonLine(out);
}

void App::sendGatewayStatus(const bool unsolicited) {
  if (!kUsbSerialNsuEnabled) return;
  JsonDocument out;
  out["v"] = 1;
  out["src"] = "tx";
  out["dst"] = "nsu";
  out["t"] = "gateway_status";
  if (unsolicited) out["mid"] = String("tx-status-") + String(millis());
  out["ts"] = millis();
  JsonObject p = out["p"].to<JsonObject>();
  p["gateway_id"] = transmitter_id_;
  p["uptime_ms"] = millis() - boot_ms_;
  p["policy_mode"] = linkPolicyModeToString(link_manager_.policyMode());
  p["active_link"] = link_manager_.activeLinkName();
  p["safe_mode"] = safe_mode_;
  p["range_test_active"] = range_test_.running;
  appendPeerConnectionsJson(p);
  nsu_uplink_.sendJsonLine(out);
}

void App::sendNsuTxHeartbeat(const char* ack_mid, const bool unsolicited) {
  if (!kUsbSerialNsuEnabled) return;
  JsonDocument out;
  out["v"] = 1;
  out["src"] = "tx";
  out["dst"] = "nsu";
  out["t"] = "tx_heartbeat";
  if (ack_mid && ack_mid[0]) {
    out["ack"] = ack_mid;
  } else if (unsolicited) {
    out["mid"] = String("tx-hb-") + String(millis());
  }
  out["ts"] = millis();
  fillTxHeartbeatPayload(out["p"].to<JsonObject>());
  nsu_uplink_.sendJsonLine(out);
}

void App::announceNsuGatewayBoot() {
  if (!kUsbSerialNsuEnabled) return;
  delay(kNsuBootAnnounceDelayMs);
  sendGatewayHello(nullptr, true);
  sendGatewayStatus(true);
  last_nsu_usb_heartbeat_ms_ = millis();
}

void App::processNsuUsbHeartbeat() {
  const unsigned long now = millis();
  if (now - last_nsu_usb_heartbeat_ms_ < kNsuUsbHeartbeatIntervalMs) return;
  last_nsu_usb_heartbeat_ms_ = now;
  sendNsuTxHeartbeat(nullptr, true);
}

bool App::handleNsuContractMessage(const JsonDocument& msg) {
  const char* type = msg["t"] | "";
  const char* mid = msg["mid"] | "";

  if (strcasecmp(type, "nsu_hello") == 0) {
    sendGatewayHello(mid, false);
    return true;
  }

  if (strcasecmp(type, "nsu_heartbeat") == 0) {
    sendNsuTxHeartbeat(mid, false);
    return true;
  }

  if (strcasecmp(type, "get_loopback_debug") == 0) {
    JsonDocument out;
    out["v"] = 1;
    out["src"] = "tx";
    out["dst"] = "nsu";
    out["t"] = "loopback_debug";
    if (mid && mid[0]) out["ack"] = mid;
    out["ok"] = true;
    out["ts"] = millis();
    JsonObject p = out["p"].to<JsonObject>();
    p["physical_output_enabled"] = false;
    p["m19_loopback_enabled"] = kM19LoopbackEnabled;
    p["usb_loopback_rx_count"] = usb_loopback_rx_count_;
    p["radio_loopback_queued_count"] = radio_loopback_queued_count_;
    p["radio_loopback_sent_count"] = radio_loopback_sent_count_;
    p["radio_loopback_send_fail_count"] = radio_loopback_send_fail_count_;
    p["radio_rx_count"] = radio_rx_count_;
    p["radio_rx_loopback_echo_count"] = radio_rx_loopback_echo_count_;
    p["radio_rx_status_count"] = radio_rx_status_count_;
    p["usb_forward_count"] = usb_forward_count_;
    p["usb_forward_loopback_echo_count"] = usb_forward_loopback_echo_count_;
    p["dropped_wrong_peer_count"] = dropped_wrong_peer_count_;
    p["dropped_unknown_kind_count"] = dropped_unknown_kind_count_;
    p["dropped_bad_crc_count"] = dropped_bad_crc_count_;
    p["dropped_parse_error_count"] = dropped_parse_error_count_;
    p["dropped_rate_limit_count"] = tx_queue_.tx_rate_limit_count;
    p["dropped_queue_full_count"] = dropped_queue_full_count_ + tx_queue_.queue_overflow_count;
    p["last_trace_id"] = last_loopback_trace_id_;
    p["last_seq"] = last_loopback_seq_debug_;
    p["last_drop_reason"] = loopback_tx_queue_.last_drop_reason;
    p["loopback_queue_depth"] = static_cast<int>(loopback_tx_queue_.length());
    p["tx_queue_depth"] = static_cast<int>(tx_queue_.length());
    p["lora_freq_mhz"] = kLoraFreqMhz;
    p["loopback_pending_seq"] = loopback_pending_seq_;
    p["loopback_pending_age_ms"] =
        loopback_pending_since_ms_ > 0 ? static_cast<long>(millis() - loopback_pending_since_ms_) : 0;
    p["loopback_pending_timeout_count"] = loopback_pending_timeout_count_;
    p["loopback_pending_wait_drop_count"] = loopback_pending_wait_drop_count_;
    p["loopback_echo_wait_window_count"] = loopback_echo_wait_window_count_;
    p["loopback_mute_window_count"] = loopback_mute_window_count_;
    p["p0_sent_count"] = p0_sent_count_;
    p["p1_sent_count"] = p1_sent_count_;
    p["p2_deferred_count"] = p2_deferred_count_;
    p["p3_deferred_count"] = p3_deferred_count_;
    p["p4_muted_count"] = p4_muted_count_;
    p["radio_rx_during_wait_count"] = radio_rx_during_wait_count_;
    p["echo_received_during_wait_count"] = echo_received_during_wait_count_;
    p["echo_wait_window_ms"] = static_cast<int>(kM19EchoWaitWindowMs);
    p["post_tx_mute_ms"] = static_cast<int>(kM19PostLoopbackMuteMs);
    p["loopback_ack_priority"] = true;
    p["loopback_single_pending"] = true;
    p["lora_listen_before_talk"] = kM19ListenBeforeTalk;
    p["lora_cad_enabled"] = kM19CadEnabled;
    p["cad_hardware_available"] = lora_.cadHardwareAvailable();
    p["cad_hardware_active"] = cad_hardware_active_ && lora_.cadHardwareAvailable();
    p["soft_lbt_active"] = soft_lbt_active_ || !lora_.cadHardwareAvailable();
    p["cad_attempt_count"] = lora_.cadAttemptCount();
    p["cad_busy_count"] = lora_.cadBusyCount();
    p["cad_clear_count"] = lora_.cadClearCount();
    p["soft_lbt_defer_count"] = soft_lbt_defer_count_;
    p["tx_backoff_count"] = tx_backoff_count_;
    p["echo_rx_window_open_count"] = echo_rx_window_open_count_;
    p["echo_rx_window_success_count"] = echo_rx_window_success_count_;
    p["echo_rx_window_timeout_count"] = echo_rx_window_timeout_count_;
    p["echo_rx_clear_mute_count"] = echo_rx_clear_mute_count_;
    p["tx_mute_expired_count"] = tx_mute_expired_count_;
    p["tx_mute_cleared_by_echo_count"] = tx_mute_cleared_by_echo_count_;
    p["quiet_mode_active"] = quiet_mode_active_;
    p["quiet_mode_enter_count"] = quiet_mode_enter_count_;
    p["quiet_mode_exit_count"] = quiet_mode_exit_count_;
    p["duplicate_echo_count"] = duplicate_echo_count_;
    p["echo_rx_window_ms"] = static_cast<int>(kM19EchoRxWindowMs);
    p["post_echo_guard_ms"] = static_cast<int>(kM19PostEchoGuardMs);
    {
      JsonDocument loraDoc;
      lora_.getStatusJson(loraDoc);
      p["lora_tx_count"] = loraDoc["tx_count"] | loraDoc["tx"] | 0;
      p["lora_rx_count"] = loraDoc["rx_count"] | loraDoc["rx"] | 0;
    }
    appendPeerConnectionsJson(p);
    nsu_uplink_.sendJsonLine(out);
    return true;
  }

  if (kM19LoopbackEnabled &&
      (strcasecmp(type, kNsuControlLoopbackSoakBegin) == 0 ||
       strcasecmp(type, kNsuControlLoopbackSoakEnd) == 0)) {
    const bool begin = strcasecmp(type, kNsuControlLoopbackSoakBegin) == 0;
    uint8_t qlevel = kM19QuietMinimal;
    {
      const char* qm = msg["p"]["quiet_mode"] | msg["p"]["quiet"] | "";
      if (strcasecmp(qm, "light") == 0) qlevel = kM19QuietLight;
      else if (strcasecmp(qm, "minimal") == 0) qlevel = kM19QuietMinimal;
      else if (strcasecmp(qm, "off") == 0) qlevel = kM19QuietOff;
      else if (strcasecmp(qm, "full") == 0) qlevel = kM19QuietFull;
    }
    {
      const char* cp = msg["p"]["cad_policy"] | "";
      if (strcasecmp(cp, "background_only") == 0) m19SetCadPolicy(kM19CadPolicyBackgroundOnly);
      else if (strcasecmp(cp, "reply_slot_skip") == 0) m19SetCadPolicy(kM19CadPolicyReplySlotSkip);
      else if (strcasecmp(cp, "off_for_probe_only") == 0) m19SetCadPolicy(kM19CadPolicyOffProbeOnly);
      else if (strcasecmp(cp, "full") == 0) m19SetCadPolicy(kM19CadPolicyFull);
    }
    const char* rfp_pending = msg["p"]["rf_profile"] | msg["p"]["radio_profile"] | "";
    {
      const bool bin_req = msg["p"]["binary_air"] | msg["p"]["bin"] | false;
      m19SetBinaryAirRuntime(begin ? bin_req : false);
    }
    if (begin && qlevel == kM19QuietOff) {
      m19SetQuietMode(false, kM19QuietOff);
    } else {
      m19SetQuietMode(begin, begin ? qlevel : kM19QuietOff);
    }
    // USB ack first — must not wait on CAD/LBT/LoRa enqueue (soak host wait is short).
    JsonDocument out;
    out["v"] = 1;
    out["src"] = "tx";
    out["dst"] = "nsu";
    out["t"] = begin ? kNsuControlLoopbackSoakBegin : kNsuControlLoopbackSoakEnd;
    if (mid && mid[0]) out["ack"] = mid;
    out["ok"] = true;
    out["ts"] = millis();
    JsonObject p = out["p"].to<JsonObject>();
    p["quiet_mode_active"] = quiet_mode_active_;
    p["quiet_mode"] = quiet_mode_level_ == kM19QuietMinimal ? "minimal"
                     : (quiet_mode_level_ == kM19QuietLight ? "light"
                     : (quiet_mode_level_ == kM19QuietFull ? "full" : "off"));
    p["rf_profile"] = rfp_pending[0] ? rfp_pending : rf_profile_id_;
    p["cad_policy"] = cad_policy_;
    p["binary_air"] = m19BinaryAirActive();
    p["active_air_format"] = m19BinaryAirActive() ? "binary_12b" : "ultra_compact";
    p["supported"] = true;
    p["physical_output_enabled"] = false;
    m19FillRadioProfileJson(p);
    nsu_uplink_.sendJsonLine(out);
    // Air soak_begin MUST go out on the CURRENT modem so Commander can RX it,
    // then both sides apply the new RF profile (otherwise BW mismatch = 0% echo).
    JsonDocument air;
    air["v"] = 1;
    air["t"] = begin ? kLoraSoakBegin : kLoraSoakEnd;
    air["mid"] = String("sq") + String(millis() % 1000000);
    if (mid && mid[0]) air["ack"] = mid;
    air["ok"] = 1;
    air["qm"] = quiet_mode_level_;
    air["rfp"] = rfp_pending[0] ? rfp_pending : rf_profile_id_;
    air["cad"] = cad_policy_;
    air["bin"] = m19BinaryAirActive() ? 1 : 0;
    enqueueJson(air, begin ? kLoraSoakBegin : kLoraSoakEnd, MsgPriority::PRIORITY_HIGH, false);
    processTxQueue();
    if (begin && rfp_pending[0]) {
      delay(80);  // allow Commander to RX soak_begin before TX retunes
      m19ApplyRadioProfile(rfp_pending);
      delay(40);
      m19RequestCommanderRadioProfile();
    } else if (!begin) {
      m19SetBinaryAirRuntime(false);
      m19ApplyRadioProfile(kM19RfProfileMedium);
      cmd_radio_profile_known_ = false;
    }
    return true;
  }

  if (kM19LoopbackEnabled && strcasecmp(type, kNsuGetRadioProfile) == 0) {
    JsonDocument out;
    out["v"] = 1;
    out["src"] = "tx";
    out["dst"] = "nsu";
    out["t"] = kNsuRadioProfileReport;
    if (mid && mid[0]) out["ack"] = mid;
    out["ok"] = true;
    out["ts"] = millis();
    JsonObject p = out["p"].to<JsonObject>();
    m19FillRadioProfileJson(p);
    nsu_uplink_.sendJsonLine(out);
    return true;
  }

  if (kM19LoopbackEnabled && strcasecmp(type, kNsuGetM19AirCapabilities) == 0) {
    JsonDocument out;
    out["v"] = 1;
    out["src"] = "tx";
    out["dst"] = "nsu";
    out["t"] = kNsuM19AirCapabilities;
    if (mid && mid[0]) out["ack"] = mid;
    out["ok"] = true;
    out["ts"] = millis();
    JsonObject p = out["p"].to<JsonObject>();
    m19FillAirCapabilitiesJson(p);
    nsu_uplink_.sendJsonLine(out);
    // Also poke Commander for live binary/BW confirmation.
    m19RequestCommanderRadioProfile();
    return true;
  }

  return false;
}

void App::sendNsuReject(const char* type, const char* ack_mid, const char* reason, const bool ok,
                        const char* rejected_type) {
  if (!kUsbSerialNsuEnabled) return;
  JsonDocument out;
  out["v"] = 1;
  out["src"] = "tx";
  out["dst"] = "nsu";
  out["t"] = type;
  if (ack_mid && ack_mid[0]) out["ack"] = ack_mid;
  out["ok"] = ok;
  out["reason"] = reason;
  out["ts"] = millis();
  JsonObject p = out["p"].to<JsonObject>();
  if (rejected_type && rejected_type[0]) p["rejected_type"] = rejected_type;
  nsu_uplink_.sendJsonLine(out);
}

void App::handleNsuSerialLine(JsonDocument& doc) {
  if (!gatewayEnabled() || !kUsbSerialNsuEnabled) {
    sendNsuReject("error", doc["mid"] | "", "gateway_disabled", false);
    return;
  }

  JsonDocument normalized;
  String norm_err;
  if (!gateway_router_.normalizeNsuMessage(doc, normalized, norm_err)) {
    sendNsuReject("protocol_error", doc["mid"] | "", norm_err.c_str(), false);
    return;
  }

  const int ver = normalized["v"] | 1;
  if (ver != 1) {
    sendNsuReject("protocol_error", normalized["mid"] | "", "unsupported_version", false);
    return;
  }

  GatewayRouter::Config cfg;
  cfg.tx_id = transmitter_id_.c_str();
  cfg.selected_vehicle_id = selected_vehicle_id_;
  cfg.enabled = gatewayEnabled();
  cfg.resolve_ping_ack = [this](uint16_t tag) { return this->m19LookupPingAckTag(tag); };
  cfg.resolve_ping_ack_seq = [this](uint16_t seq) { return this->m19LookupPingAckBySeq(seq); };
  gateway_router_.setConfig(cfg);

  const char* nsu_type = normalized["t"] | "";
  const char* nsu_mid = normalized["mid"] | "";
  const char* dst = normalized["dst"] | "";

  if (handleNsuContractMessage(normalized)) return;

  JsonDocument nsu_response;
  String ack_mid;
  if (link_manager_.handleNsuCommand(normalized, doc, nsu_response, ack_mid)) {
    if (strcmp(nsu_response["t"] | "", "links_snapshot") == 0) {
      // Merge peer counters into existing p (radio links already filled).
      JsonObject p = nsu_response["p"].is<JsonObject>() ? nsu_response["p"].as<JsonObject>()
                                                         : nsu_response["p"].to<JsonObject>();
      appendPeerConnectionsJson(p);
    }
    nsu_uplink_.sendJsonLine(nsu_response);
    return;
  }

  JsonVariantConst pvar = normalized["p"];
  JsonObjectConst p = pvar.is<JsonObject>() ? pvar.as<JsonObjectConst>() : JsonObjectConst();
  nsu_preferred_link_ = p["link"] | normalized["link"] | "";
  const char* lp = normalized["link_policy"] | p["link_policy"] | "";
  if (lp[0] && strcasecmp(lp, "manual") == 0 && nsu_preferred_link_.length() == 0) {
    nsu_preferred_link_ = link_manager_.primaryLinkName();
  }

  if (strcasecmp(nsu_type, "ping") == 0) {
    const String link = nsu_preferred_link_.length() > 0 ? nsu_preferred_link_
                                                         : String(link_manager_.activeLinkName());
    emitNsuPingDiagnostic("usb_ping_received", nsu_mid, dst, link.c_str());
    emitNsuPingDiagnostic("ping_routed_to_linkmanager", nsu_mid, dst, link.c_str());
  }

  const bool is_m19_loopback =
      kM19LoopbackEnabled &&
      (strcasecmp(nsu_type, kNsuControlLoopbackPing) == 0 ||
       strcasecmp(nsu_type, kNsuControlLoopbackIntentEcho) == 0 ||
       strcasecmp(nsu_type, kNsuControlNeutralEcho) == 0);
  const bool is_m19_bench =
      kM19LoopbackEnabled &&
      (strcasecmp(nsu_type, kNsuBenchOutputEnable) == 0 ||
       strcasecmp(nsu_type, kNsuBenchOutputDisable) == 0 ||
       strcasecmp(nsu_type, kNsuBenchNeutral) == 0 ||
       strcasecmp(nsu_type, kNsuBenchSteeringTest) == 0 ||
       strcasecmp(nsu_type, kNsuBenchOutputStatus) == 0);

  JsonObjectConst nsu_p = p;
  const int32_t loopback_seq = nsu_p.isNull() ? 0 : (nsu_p["seq"] | 0);

  // M19: gateway_ack = accepted into processing (before LoRa admit).
  if (is_m19_loopback || is_m19_bench) {
    sendLoopbackUsbStage("gateway_ack", nsu_mid, dst, loopback_seq, true, false, "accepted");
  }

  String reason;
  String route_ack_mid;
  const bool routed = gateway_router_.routeNsuToLora(normalized, reason, route_ack_mid);

  if (!routed) {
    if (is_m19_loopback || is_m19_bench) {
      const char* drop = reason.length() > 0 ? reason.c_str() : "no_route";
      if (strcmp(drop, "send_failed") == 0) drop = "rate_limited";
      loopback_tx_queue_.noteDrop(drop);
      sendLoopbackUsbStage("gateway_ack", nsu_mid, dst, loopback_seq, false, false, drop);
    } else if (reason == "control_disabled") {
      sendNsuReject("command_rejected", nsu_mid, reason.c_str(), false, nsu_type);
    } else {
      sendNsuReject("error", nsu_mid, reason.length() > 0 ? reason.c_str() : "route_failed", false);
    }
    return;
  }

  last_nsu_route_ok_ms_ = millis();
  nsu_uplink_.noteRouteOk();

  // M19: gateway_routed = admitted to LoRa-safe loopback queue.
  if (is_m19_loopback || is_m19_bench) {
    sendLoopbackUsbStage("gateway_routed", nsu_mid, dst, loopback_seq, true, true, "routed");
  }

  if (dst && (strncasecmp(dst, "swarm", 5) == 0 || strcasecmp(nsu_type, "swarm_task_mock") == 0 ||
              strcasecmp(nsu_type, "swarm_task") == 0)) {
    JsonDocument mock;
    mock["v"] = 1;
    mock["src"] = "tx";
    mock["dst"] = "nsu";
    mock["t"] = "swarm_route_mock";
    mock["ack"] = nsu_mid;
    mock["ok"] = true;
    mock["ts"] = millis();
    JsonObject p = mock["p"].to<JsonObject>();
    p["target"] = dst;
    p["status"] = "mock_only";
    nsu_uplink_.sendJsonLine(mock);
    return;
  }

  if (strcasecmp(nsu_type, "range_test_start") == 0 || strcasecmp(nsu_type, "range_test_stop") == 0 ||
      strcasecmp(nsu_type, "range_test_reset") == 0) {
    JsonDocument ack;
    ack["v"] = 1;
    ack["src"] = "tx";
    ack["dst"] = "nsu";
    ack["t"] = "command_ack";
    ack["ack"] = nsu_mid;
    ack["ok"] = true;
    ack["ts"] = millis();
    JsonObject p = ack["p"].to<JsonObject>();
    p["command"] = nsu_type;
    nsu_uplink_.sendJsonLine(ack);
  }
}

void App::forwardLoraToNsu(JsonDocument& doc, const char* type, const int rssi,
                            const float snr) {
  ++radio_rx_count_;
  gateway_router_.noteNavRx(type);
  if (m19InEchoWaitWindow()) {
    ++radio_rx_during_wait_count_;
  }
  if (type && (strcmp(type, "lb_pong") == 0 || strcmp(type, "lb_iecho") == 0 ||
               strcmp(type, "lb_necho") == 0 || strcmp(type, "control_loopback_pong") == 0 ||
               strcmp(type, "control_loopback_intent_echo") == 0 ||
               strcmp(type, "control_neutral_echo") == 0)) {
    ++radio_rx_loopback_echo_count_;
    if (m19InEchoWaitWindow()) ++echo_received_during_wait_count_;
    const int32_t echo_seq = doc["p"]["seq"] | 0;
    if (last_echo_seq_cleared_ == echo_seq && echo_seq != 0) {
      ++duplicate_echo_count_;
    } else {
      m19ClearMuteOnEchoRx(echo_seq);
    }
    last_loopback_trace_id_ = doc["ack"] | doc["mid"] | "";
  }
  if (type && (strcmp(type, "v_st") == 0 || strcmp(type, "vehicle_status") == 0 ||
               strcmp(type, "status") == 0)) {
    ++radio_rx_status_count_;
  }
  if (!kUsbSerialNsuEnabled) {
    char msg[48];
    snprintf(msg, sizeof(msg), "%s no_route", type ? type : "unknown");
    logger_.info("nsu_drop", msg);
    gateway_router_.noteNavDrop(type, "no_route");
    return;
  }
  if (!gateway_router_.shouldForwardLoraType(type)) {
    char msg[48];
    snprintf(msg, sizeof(msg), "%s not_allowed", type ? type : "unknown");
    logger_.info("nsu_drop", msg);
    gateway_router_.noteNavDrop(type, "not_allowed");
    return;
  }
  if (protocolTypeIs(doc, "pong", nullptr)) return;

  JsonDocument out;
  if (!gateway_router_.buildNsuFromLora(doc, type, rssi, snr, out)) {
    char msg[48];
    snprintf(msg, sizeof(msg), "%s malformed", type ? type : "unknown");
    logger_.warn("nsu_drop", msg);
    gateway_router_.noteNavDrop(type, "malformed");
    return;
  }

  String line;
  if (serializeJson(out, line) == 0) {
    char msg[48];
    snprintf(msg, sizeof(msg), "%s malformed", type ? type : "unknown");
    logger_.warn("nsu_drop", msg);
    gateway_router_.noteNavDrop(type, "malformed");
    return;
  }
  if (line.length() > kNsuMaxLineBytes) {
    char msg[48];
    snprintf(msg, sizeof(msg), "%s too_large", type ? type : "unknown");
    logger_.warn("nsu_drop", msg);
    gateway_router_.noteNavDrop(type, "too_large");
    return;
  }

  if (!nsu_uplink_.sendJsonLine(out)) {
    char msg[48];
    snprintf(msg, sizeof(msg), "%s queue_full", type ? type : "unknown");
    logger_.warn("nsu_drop", msg);
    ++dropped_queue_full_count_;
    gateway_router_.noteNavDrop(type, "queue_full");
    return;
  }
  ++usb_forward_count_;
  if (type && (strcmp(type, "lb_pong") == 0 || strcmp(type, "lb_iecho") == 0 ||
               strcmp(type, "lb_necho") == 0 || strcmp(type, "control_loopback_pong") == 0 ||
               strcmp(type, "control_loopback_intent_echo") == 0 ||
               strcmp(type, "control_neutral_echo") == 0)) {
    ++usb_forward_loopback_echo_count_;
  }
  gateway_router_.noteForwardedFromLora(type);
  logger_.info("nsu_fwd", type ? type : "msg");
}

void App::getNsuUplinkStatusJson(JsonDocument& doc) const {
  nsu_uplink_.getStatusJson(doc);
  doc["rejected_control_count"] = gateway_router_.stats().rejected_control_count;
  doc["routed_to_lora_count"] = gateway_router_.stats().routed_to_lora_count;
  doc["forwarded_from_lora_count"] = gateway_router_.stats().forwarded_from_lora_count;
  doc["nav_gps_rx_count"] = gateway_router_.stats().nav_gps_rx_count;
  doc["nav_imu_rx_count"] = gateway_router_.stats().nav_imu_rx_count;
  doc["nav_gps_forwarded_count"] = gateway_router_.stats().nav_gps_forwarded_count;
  doc["nav_imu_forwarded_count"] = gateway_router_.stats().nav_imu_forwarded_count;
  doc["nav_full_forwarded_count"] = gateway_router_.stats().nav_full_forwarded_count;
  doc["nav_drop_unknown_kind"] = gateway_router_.stats().nav_drop_unknown_kind;
  doc["nav_drop_payload_too_large"] = gateway_router_.stats().nav_drop_payload_too_large;
  doc["last_nav_drop_reason"] = gateway_router_.stats().last_nav_drop_reason;
  doc["last_route_error"] = gateway_router_.stats().last_route_error;
  doc["operation_mode"] = operationModeToString(mode_.operationMode());
  doc["gateway_enabled"] = gatewayEnabled();
  doc["active_link"] = link_manager_.activeLinkName();
  doc["policy_mode"] = linkPolicyModeToString(link_manager_.policyMode());
}

void App::resetNsuUplinkStats() {
  nsu_uplink_.resetStats();
  gateway_router_.resetStats();
}

bool App::sendNsuTestLine() { return nsu_uplink_.sendTestLine(); }
