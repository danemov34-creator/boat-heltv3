#include "app.h"

#include <WiFi.h>
#include <cstring>

#include "hardware_config.h"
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
  if (millis() - last_hb >= kTxHeartbeatIntervalMs &&
      (mode_.operationMode() == OperationMode::GATEWAY_NSU ||
       mode_.operationMode() == OperationMode::DIRECT_SINGLE)) {
    last_hb = millis();
    sendTxHeartbeat();
  }

  if (range_test_.running) {
    static unsigned long last_rng = 0;
    if (millis() - last_rng >= kRangeTestIntervalMs) {
      last_rng = millis();
      sendRangePacket();
    }
  }

  protocol_.checkPingTimeout(millis());
  const bool link_ok =
      protocol_.last_seen_ms > 0 && (millis() - protocol_.last_seen_ms) < kHeartbeatTimeoutMs;
  protocol_.setConnected(link_ok);
  protocol_.updateLinkHealth(millis());
  fleet_online_ = link_ok;
  nsu_connected_prev_ = nsu_connected_;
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
  if (strcmp(type, "mc") == 0 || strcmp(type, "ping") == 0 || strcmp(type, "ack") == 0)
    return MsgPriority::PRIORITY_HIGH;
  if (strcmp(type, "tx_hb") == 0 || strcmp(type, "veh_hb") == 0) return MsgPriority::PRIORITY_NORMAL;
  if (strcmp(type, "raw") == 0 || strcmp(type, "rng") == 0) return MsgPriority::PRIORITY_LOW;
  return MsgPriority::PRIORITY_NORMAL;
}

bool App::requiresAckForType(const char* type) const {
  if (!type) return false;
  return strcmp(type, "stop") == 0;
}

bool App::transmitNow(const String& line, const char* type_hint, const MsgPriority priority,
                       const bool requires_ack, const String& mid) {
  const unsigned long now = millis();
  if (now - last_lora_tx_ms_ < kMinLoraTxIntervalMs) {
    ++tx_queue_.tx_rate_limit_count;
    tx_queue_.last_rate_limit_ms = now;
    return false;
  }
  if (!lora_.sendLine(line, type_hint)) return false;
  last_lora_tx_ms_ = now;
  protocol_.onTx(type_hint, line.length());
  tx_queue_.sent_by_priority[static_cast<uint8_t>(priority)]++;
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
  if (transmitNow(line, type_hint, priority, requires_ack, mid)) return true;
  return tx_queue_.enqueue(line, type_hint, priority, requires_ack, mid);
}

void App::processTxQueue() {
  if (tx_queue_.empty()) return;
  const unsigned long now = millis();
  if (now - last_lora_tx_ms_ < kMinLoraTxIntervalMs) return;
  QueuedLoraMessage msg;
  if (!tx_queue_.pop(msg)) return;
  if (!transmitNow(msg.line, msg.type_hint.c_str(), msg.priority, msg.requires_ack, msg.mid)) {
    tx_queue_.enqueue(msg.line, msg.type_hint.c_str(), msg.priority, msg.requires_ack, msg.mid);
  }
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
  enqueueJson(hb, "tx_hb", MsgPriority::PRIORITY_NORMAL, false);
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

  if (protocolTypeIs(doc, "bind_ack", nullptr)) {
    handleBindAck(doc);
    return;
  }

  if (protocolTypeIs(doc, "unbind_ack", nullptr)) {
    handleUnbindAck(doc);
    return;
  }

  if (protocolTypeIs(doc, "veh_hb", "vehicle_heartbeat")) {
    String vid = doc["vid"] | doc["vehicle_id"] | "";
    const String nid = doc["nid"] | doc["node_id"] | "";
    const String hid = doc["hid"] | doc["hardware_uid"] | "";
    if (vid.length() == 0) vid = hid.length() > 0 ? hid : String("unknown");
    FleetEntry* e = upsertFleetEntry(vid, nid);
    if (!e) return;
    e->last_seen_ms = millis();
    e->rssi_last = rssi;
    e->snr_last = snr;
    ++e->heartbeat_count;
    const uint32_t seq = protocolGetSeq(doc);
    if (seq > 0 && e->has_seq && seq > e->last_seq + 1) e->packets_lost += (seq - e->last_seq - 1);
    if (seq > 0) {
      e->last_seq = seq;
      e->has_seq = true;
    }
    updateFleetHealth(*e);
    vehicle_id_ = vid;
    node_id_ = nid;
    protocol_.updateSeq(seq);
    if (bound_ && bound_vehicle_id_ == vid) bound_node_id_ = nid;
    updateBindFromVehicleHeartbeat(vid, nid, doc.as<JsonObjectConst>());
    failsafe_vehicle_lost_ = false;
    refreshModeBlockReason();
    if (gatewayEnabled() && kUsbSerialNsuEnabled) {
      link_manager_.noteLoraRx("lora_heltec", rssi, snr);
      forwardLoraToNsu(doc, type, rssi, snr);
    }
    return;
  }

  if (protocolTypeIs(doc, "pong", nullptr)) {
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
      protocolTypeIs(doc, "id_ack", nullptr) || protocolTypeIs(doc, "v_st", nullptr)) {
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
  for (int i = 0; i < fleet_count_; ++i)
    if (fleet_[i].vehicle_id == vehicle_id) return &fleet_[i];
  return nullptr;
}

const FleetEntry* App::findFleetEntry(const String& vehicle_id) const {
  for (int i = 0; i < fleet_count_; ++i)
    if (fleet_[i].vehicle_id == vehicle_id) return &fleet_[i];
  return nullptr;
}

FleetEntry* App::upsertFleetEntry(const String& vehicle_id, const String& node_id) {
  if (FleetEntry* e = findFleetEntry(vehicle_id)) return e;
  if (fleet_count_ >= kFleetMaxVehicles) return nullptr;
  fleet_[fleet_count_].vehicle_id = vehicle_id;
  fleet_[fleet_count_].node_id = node_id;
  return &fleet_[fleet_count_++];
}

bool App::isVehicleOnline(const String& vehicle_id) const {
  const FleetEntry* e = findFleetEntry(vehicle_id);
  return e && e->last_seen_ms > 0 && (millis() - e->last_seen_ms) < kHeartbeatTimeoutMs;
}

int App::countOnlineFleet() const {
  int n = 0;
  for (int i = 0; i < fleet_count_; ++i)
    if (fleet_[i].last_seen_ms > 0 && (millis() - fleet_[i].last_seen_ms) < kHeartbeatTimeoutMs) ++n;
  return n;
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

void App::getLinksJson(JsonDocument& doc) const { link_manager_.appendLinksSnapshot(doc); }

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
  doc["uptime_ms"] = millis() - boot_ms_;
  doc["fleet_online_count"] = countOnlineFleet();
  doc["failsafe_vehicle_lost"] = failsafe_vehicle_lost_;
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
    const bool on = e.last_seen_ms > 0 && (millis() - e.last_seen_ms) < kHeartbeatTimeoutMs;
    if (on) ++online;
    JsonObject v = vehicles.add<JsonObject>();
    v["vehicle_id"] = e.vehicle_id;
    v["node_id"] = e.node_id;
    v["online"] = on;
    v["last_seen_age_ms"] = e.last_seen_ms > 0 ? millis() - e.last_seen_ms : 0;
    v["rssi_last"] = e.rssi_last;
    v["snr_last"] = e.snr_last;
    v["heartbeat_count"] = e.heartbeat_count;
    v["link_health_score"] = e.link_health_score;
    v["bound"] = bound_ && bound_vehicle_id_ == e.vehicle_id;
    v["selected"] = selected_vehicle_id_ == e.vehicle_id;
  }
  doc["online_count"] = online;
  doc["selected_vehicle_id"] = selected_vehicle_id_;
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
  if (!link_manager_.resolveLinkForSend(nsu_preferred_link_, link_name, error_out)) return false;
  if (link_name == "lora_heltec") {
    String lora_line;
    if (serializeJson(doc, lora_line) == 0) {
      error_out = "send_failed";
      return false;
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
      error_out = "send_failed";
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
}

void App::fillTxHeartbeatPayload(JsonObject p) const {
  p["tx_id"] = transmitter_id_;
  p["operation_mode"] = operationModeToString(mode_.operationMode());
  p["safe_mode"] = safe_mode_;
  p["range_test_active"] = range_test_.running;
  p["policy_mode"] = linkPolicyModeToString(link_manager_.policyMode());
  p["active_link"] = link_manager_.activeLinkName();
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
  p["links_available"] = countOnlineFleet() > 0 ? 1 : 0;
  p["fleet_seen"] = fleet_count_;
  p["safe_mode"] = safe_mode_;
  p["range_test_active"] = range_test_.running;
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
  gateway_router_.setConfig(cfg);

  const char* nsu_type = normalized["t"] | "";
  const char* nsu_mid = normalized["mid"] | "";
  const char* dst = normalized["dst"] | "";

  if (handleNsuContractMessage(normalized)) return;

  JsonDocument nsu_response;
  String ack_mid;
  if (link_manager_.handleNsuCommand(normalized, doc, nsu_response, ack_mid)) {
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

  String reason;
  String route_ack_mid;
  const bool routed = gateway_router_.routeNsuToLora(normalized, reason, route_ack_mid);

  if (!routed) {
    if (reason == "control_disabled") {
      sendNsuReject("command_rejected", nsu_mid, reason.c_str(), false, nsu_type);
    } else {
      sendNsuReject("error", nsu_mid, reason.length() > 0 ? reason.c_str() : "route_failed", false);
    }
    return;
  }

  last_nsu_route_ok_ms_ = millis();
  nsu_uplink_.noteRouteOk();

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
  if (!kUsbSerialNsuEnabled || !gateway_router_.shouldForwardLoraType(type)) return;
  if (protocolTypeIs(doc, "pong", nullptr)) return;

  JsonDocument out;
  if (!gateway_router_.buildNsuFromLora(doc, type, rssi, snr, out)) return;

  nsu_uplink_.sendJsonLine(out);
  gateway_router_.noteForwardedFromLora();
}

void App::getNsuUplinkStatusJson(JsonDocument& doc) const {
  nsu_uplink_.getStatusJson(doc);
  doc["rejected_control_count"] = gateway_router_.stats().rejected_control_count;
  doc["routed_to_lora_count"] = gateway_router_.stats().routed_to_lora_count;
  doc["forwarded_from_lora_count"] = gateway_router_.stats().forwarded_from_lora_count;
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
