#include "pult_input_manager.h"

#include "hardware_config.h"
#include "usb_hid_backend.h"
#include "usb_hid_host_driver.h"
#include "usb_hid_pult_config.h"
#include "usb_hid_pult_input.h"

namespace {

int16_t clamp1000(const int16_t v) {
  if (v < -1000) return -1000;
  if (v > 1000) return 1000;
  return v;
}

int16_t applyDeadzone(const int16_t v, const int deadzone) {
  if (abs(v) <= deadzone) return 0;
  return v;
}

class WebVirtualPultInput : public PultInputDriver {
 public:
  bool begin() override { return true; }
  void update(const uint32_t) override {}

  bool isSupported() const override { return true; }
  bool isConnected() const override {
    return last_input_ms_ > 0 && (millis() - last_input_ms_) < kPultInputTimeoutMs;
  }
  bool hasFreshInput(const uint32_t nowMs) const override {
    return last_input_ms_ > 0 && (nowMs - last_input_ms_) < kPultInputTimeoutMs;
  }

  int16_t throttle() const override { return throttle_; }
  int16_t steering() const override { return steering_; }
  int16_t aux1() const override { return aux1_; }
  int16_t aux2() const override { return aux2_; }
  const char* name() const override { return "web_virtual"; }
  const char* status() const override { return isConnected() ? "OK" : "waiting_input"; }

  void setInput(const int16_t thr, const int16_t str, const int16_t a1, const int16_t a2,
                const uint32_t nowMs, const int deadzone) {
    throttle_ = applyDeadzone(clamp1000(thr), deadzone);
    steering_ = applyDeadzone(clamp1000(str), deadzone);
    aux1_ = clamp1000(a1);
    aux2_ = clamp1000(a2);
    last_input_ms_ = nowMs;
  }

  uint32_t lastInputMs() const { return last_input_ms_; }

 private:
  int16_t throttle_ = 0;
  int16_t steering_ = 0;
  int16_t aux1_ = 0;
  int16_t aux2_ = 0;
  uint32_t last_input_ms_ = 0;
};

class SerialCrsfOrPpmInput : public PultInputDriver {
 public:
  bool begin() override { return true; }
  void update(const uint32_t) override {}

  bool isSupported() const override { return false; }
  bool isConnected() const override { return false; }
  bool hasFreshInput(const uint32_t) const override { return false; }
  int16_t throttle() const override { return 0; }
  int16_t steering() const override { return 0; }
  int16_t aux1() const override { return 0; }
  int16_t aux2() const override { return 0; }
  const char* name() const override { return "serial_crsf_ppm"; }
  const char* status() const override { return "future driver"; }
  const char* lastError() const override { return "CRSF/Serial driver not implemented"; }
};

WebVirtualPultInput g_web_virtual;
SerialCrsfOrPpmInput g_serial_crsf;

void driverToJson(JsonObject obj, PultInputDriver* d, const uint32_t nowMs) {
  obj["name"] = d->name();
  obj["driver"] = d->name();
  obj["supported"] = d->isSupported();
  obj["available"] = d->isSupported();
  obj["connected"] = d->isConnected();
  obj["fresh"] = d->hasFreshInput(nowMs);
  obj["status"] = d->status();
  obj["last_error"] = d->lastError();
  if (strcmp(d->name(), "usb_hid") == 0) {
    static_cast<UsbHidPultInput*>(d)->appendDiagnostics(obj, nowMs);
  }
}
}  // namespace

bool PultInputManager::begin() {
  web_virtual_ = &g_web_virtual;
  usb_hid_ = &usbHidPultInputInstance();
  serial_crsf_ = &g_serial_crsf;
  web_virtual_->begin();
  usb_hid_->begin();
  serial_crsf_->begin();
  if (defaultPultDriverUsbHid() && usb_hid_ && usb_hid_->isSupported()) {
    active_ = usb_hid_;
  } else {
    active_ = web_virtual_;
  }
  deadzone_ = kPultDeadzone;
  input_timeout_ms_ = kPultInputTimeoutMs;
  return true;
}

void PultInputManager::update(const uint32_t nowMs) {
  if (usbHidPultCompiled()) usbHidHostDriverInstance().update(nowMs);
  if (web_virtual_) web_virtual_->update(nowMs);
  if (usb_hid_) usb_hid_->update(nowMs);
  if (serial_crsf_) serial_crsf_->update(nowMs);
  if (active_ && active_->hasFreshInput(nowMs)) last_input_ms_ = nowMs;
}

bool PultInputManager::selectDriver(const char* name, String& error_out) {
  if (!name) {
    error_out = "driver required";
    return false;
  }
  PultInputDriver* next = nullptr;
  if (strcmp(name, "web_virtual") == 0) next = web_virtual_;
  else if (strcmp(name, "usb_hid") == 0) next = usb_hid_;
  else if (strcmp(name, "serial_crsf_ppm") == 0) next = serial_crsf_;
  else {
    error_out = "unknown_driver";
    return false;
  }
  if (!next->isSupported()) {
    error_out = "driver_not_supported";
    return false;
  }
  active_ = next;
  return true;
}

const char* PultInputManager::driverLastError(const char* name) const {
  PultInputDriver* d = nullptr;
  if (!name) return "";
  if (strcmp(name, "web_virtual") == 0) d = web_virtual_;
  else if (strcmp(name, "usb_hid") == 0) d = usb_hid_;
  else if (strcmp(name, "serial_crsf_ppm") == 0) d = serial_crsf_;
  return d ? d->lastError() : "";
}

const char* PultInputManager::activeDriverName() const {
  return active_ ? active_->name() : "";
}

bool PultInputManager::setVirtualInput(const int16_t throttle, const int16_t steering,
                                        const int16_t aux1, const int16_t aux2,
                                        const uint32_t nowMs) {
  g_web_virtual.setInput(throttle, steering, aux1, aux2, nowMs, deadzone_);
  last_input_ms_ = nowMs;
  ++input_count_;
  return true;
}

bool PultInputManager::getHidMappingJson(JsonDocument& doc) const {
  JsonObject obj = doc.to<JsonObject>();
  hidMappingToJson(usbHidPultInputInstance().mapping(), obj);
  return true;
}

bool PultInputManager::setHidMapping(const JsonObject obj, String& error_out) {
  HidMappingConfig cfg = usbHidPultInputInstance().mapping();
  if (!hidMappingFromJson(obj, cfg, error_out)) return false;
  usbHidPultInputInstance().mapping() = cfg;
  usbHidPultInputInstance().applyNormalizedFromRaw();
  error_out = "";
  return true;
}

void PultInputManager::resetHidMapping() {
  usbHidPultInputInstance().resetMappingDefaults();
  usbHidPultInputInstance().applyNormalizedFromRaw();
}

void PultInputManager::calibrateHidNeutral() { usbHidPultInputInstance().calibrateNeutral(); }

const char* PultInputManager::usbStatusLine() const {
  if (!active_ || strcmp(active_->name(), "usb_hid") != 0) return "";
  if (!usbHidPultCompiled()) return "NO HOST";
  if (!usb_hid_->isSupported()) return "NO HOST";
  if (!usb_hid_->isConnected()) return "NO DEV";
  if (!usb_hid_->hasFreshInput(millis())) return "STALE";
  return "OK";
}

bool PultInputManager::isConnected() const { return active_ && active_->isConnected(); }

bool PultInputManager::hasFreshInput(const uint32_t nowMs) const {
  return active_ && active_->hasFreshInput(nowMs);
}

int16_t PultInputManager::throttle() const { return active_ ? active_->throttle() : 0; }

int16_t PultInputManager::steering() const { return active_ ? active_->steering() : 0; }

int16_t PultInputManager::aux1() const { return active_ ? active_->aux1() : 0; }

int16_t PultInputManager::aux2() const { return active_ ? active_->aux2() : 0; }

String PultInputManager::blockReason(const uint32_t nowMs) const {
  if (!active_) return "no_driver";
  if (!active_->isSupported()) return "driver_not_supported";
  if (!active_->isConnected()) return "pult_not_connected";
  if (!active_->hasFreshInput(nowMs)) return "pult_input_stale";
  return "";
}

String PultInputManager::detectionBlockReason(const uint32_t nowMs) const {
  if (!active_) return "input_driver_missing";
  if (usbHidPultCompiled() && strcmp(active_->name(), "web_virtual") == 0 &&
      defaultPultDriverUsbHid()) {
    return "driver_not_selected";
  }
  if (strcmp(active_->name(), "usb_hid") == 0) {
    if (!usbHidPultCompiled()) return "usb_host_not_available";
    if (!usb_hid_->isSupported()) return "usb_host_not_available";
    if (!usb_hid_->isConnected()) return "pult_not_connected";
    if (!usb_hid_->hasFreshInput(nowMs)) return "pult_input_stale";
    return "";
  }
  if (strcmp(active_->name(), "serial_crsf_ppm") == 0) {
    if (!active_->isSupported()) return "input_driver_missing";
    return "pult_not_connected";
  }
  if (strcmp(active_->name(), "web_virtual") == 0) {
    if (!active_->isConnected()) return "pult_not_connected";
    if (!active_->hasFreshInput(nowMs)) return "pult_input_stale";
    return "";
  }
  return blockReason(nowMs);
}

bool PultInputManager::isDriverAvailable(const char* name) const {
  if (!name) return false;
  if (strcmp(name, "web_virtual") == 0) return web_virtual_ && web_virtual_->isSupported();
  if (strcmp(name, "usb_hid") == 0) return usb_hid_ && usb_hid_->isSupported();
  if (strcmp(name, "serial_crsf_ppm") == 0) return serial_crsf_ && serial_crsf_->isSupported();
  if (strcmp(name, "none") == 0) return true;
  return false;
}

uint32_t PultInputManager::reportCount() const {
  if (!usbHidPultCompiled()) return 0;
  return usbHidBackendInstance().reportCount();
}

void PultInputManager::resetReportCount() {
  if (!usbHidPultCompiled()) return;
  usbHidHostDriverInstance().resetReportCount();
}

PultInputStatus PultInputManager::getInputStatus(const uint32_t nowMs) const {
  PultInputStatus st{};
  const char* driver = activeDriverName();
  st.active_driver = driver;
  st.driver = driver;
  st.source = driver;
  const bool usb_host = usbHidPultCompiled() && usb_hid_ && usb_hid_->isSupported();
  st.interface_name = pultInterfaceFromDriver(driver, usb_host);
  st.available = isDriverAvailable(driver);
  st.connected = isConnected();
  st.report_count = reportCount();
  st.last_seen_ms = last_input_ms_;
  st.input_age_ms = last_input_ms_ > 0 ? nowMs - last_input_ms_ : 0;
  st.raw_supported = usb_host || (active_ && strcmp(active_->name(), "web_virtual") == 0);
  st.control_allowed = false;
  st.detection_phase_only = kPultDetectionPhaseOnly;
  if (active_) st.last_error = active_->lastError();
  const String br = detectionBlockReason(nowMs);
  if (br.length() > 0) strlcpy(st.block_reason, br.c_str(), sizeof(st.block_reason));
  if (kPultDetectionPhaseOnly) {
    strlcpy(st.control_block_reason, "detection_phase_only", sizeof(st.control_block_reason));
  }
  if (usbHidPultCompiled()) {
    PultInputStatus usb_st{};
    usbHidHostDriverInstance().fillStatus(usb_st, nowMs);
    if (strcmp(driver, "usb_hid") == 0) {
      st.connected = usb_st.connected;
      st.available = usb_st.available;
      st.interface_name = usb_st.interface_name;
      st.report_count = usb_st.report_count;
      st.last_report_ms = usb_st.last_report_ms;
      st.last_seen_ms = usb_st.last_seen_ms > 0 ? usb_st.last_seen_ms : st.last_seen_ms;
      st.input_age_ms = usb_st.input_age_ms;
      st.last_report_size = usb_st.last_report_size;
      st.axis_count = usb_st.axis_count;
      st.button_count = usb_st.button_count;
      st.hat_count = usb_st.hat_count;
      st.host_power = usb_st.host_power;
      st.vbus_known = usb_st.vbus_known;
      st.vbus_present = usb_st.vbus_present;
      st.device_vid = usb_st.device_vid;
      st.device_pid = usb_st.device_pid;
      st.manufacturer = usb_st.manufacturer;
      st.product = usb_st.product;
      if (usb_st.last_error && usb_st.last_error[0]) st.last_error = usb_st.last_error;
      strlcpy(st.last_report_hex_preview, usb_st.last_report_hex_preview,
              sizeof(st.last_report_hex_preview));
    }
    if (!usb_host) {
      st.last_error = usbHidPultInputInstance().lastError();
      if (!st.last_error || !st.last_error[0]) st.last_error = "usb_host_not_available";
      st.available = false;
      st.host_power = "off";
    }
  } else if (strcmp(driver, "usb_hid") == 0) {
    st.last_error = "usb_host_not_available";
    st.available = false;
    st.host_power = "off";
  }
  return st;
}

void PultInputManager::getStatusJson(JsonDocument& doc, const uint32_t nowMs) const {
  const PultInputStatus input_st = getInputStatus(nowMs);
  doc["active_driver"] = activeDriverName();
  doc["driver"] = activeDriverName();
  doc["available"] = input_st.available;
  doc["interface"] = input_st.interface_name;
  doc["report_count"] = input_st.report_count;
  doc["input_age_ms"] = input_st.input_age_ms;
  doc["control_block_reason"] = input_st.control_block_reason;
  doc["usb_hid_compiled"] = usbHidPultCompiled();
  doc["usb_host_enabled"] = usbHidPultInputInstance().usbHostEnabled();
  doc["implementation"] = usbHidImplementationName();
  doc["build_env"] = usbHidBackendEnvName();
  doc["backend"] = usbHidBackendSelectedName();
  doc["default_driver_usb_hid"] = defaultPultDriverUsbHid();
  if (!usbHidPultCompiled() || !usbHidPultInputInstance().usbHostEnabled()) {
    doc["usb_hid_disabled_reason"] = usbHidPultInputInstance().lastError();
  } else {
    doc["usb_hid_disabled_reason"] = "";
  }
  JsonArray drivers = doc["drivers"].to<JsonArray>();
  if (web_virtual_) driverToJson(drivers.add<JsonObject>(), web_virtual_, nowMs);
  if (usb_hid_) driverToJson(drivers.add<JsonObject>(), usb_hid_, nowMs);
  if (serial_crsf_) driverToJson(drivers.add<JsonObject>(), serial_crsf_, nowMs);
  doc["throttle"] = throttle();
  doc["steering"] = steering();
  doc["aux1"] = aux1();
  doc["aux2"] = aux2();
  doc["normalized"] = true;
  doc["deadzone"] = deadzone_;
  doc["last_input_ms"] = last_input_ms_;
  doc["input_age_ms"] = last_input_ms_ > 0 ? nowMs - last_input_ms_ : 0;
  doc["input_timeout_ms"] = input_timeout_ms_;
  const String br = blockReason(nowMs);
  doc["block_reason"] = br.length() > 0 ? br : "";
  doc["input_count"] = input_count_;
  doc["timeout_count"] = timeout_count_;
  doc["connected"] = isConnected();
  doc["fresh"] = hasFreshInput(nowMs);
  doc["source"] = input_st.source;
  doc["detection_block_reason"] = input_st.block_reason;
  doc["control_allowed"] = false;
  doc["control_runtime_enabled"] = kPultControlRuntimeEnabled;
  doc["detection_phase_only"] = kPultDetectionPhaseOnly;
  JsonObject drivers_meta = doc["drivers_meta"].to<JsonObject>();
  drivers_meta["web_virtual"] = isDriverAvailable("web_virtual");
  drivers_meta["usb_hid"] = isDriverAvailable("usb_hid");
  drivers_meta["serial_crsf_ppm"] = isDriverAvailable("serial_crsf_ppm");
}
