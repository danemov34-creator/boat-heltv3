#include "usb_hid_pult_input.h"

#include <cstdio>

#include "hardware_config.h"
#include "usb_hid_backend.h"
#include "usb_hid_pult_config.h"

namespace {
UsbHidPultInput g_usb_hid;

void bytesToHex(const uint8_t* data, const size_t len, char* out, const size_t out_len) {
  if (!out || out_len == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  const size_t max_bytes = (out_len - 1) / 3;
  const size_t n = len < max_bytes ? len : max_bytes;
  for (size_t i = 0; i < n; ++i) {
    pos += snprintf(out + pos, out_len - pos, "%02x%s", data[i], (i + 1 < n) ? " " : "");
    if (pos >= out_len - 1) break;
  }
}
}  // namespace

UsbHidPultInput& usbHidPultInputInstance() { return g_usb_hid; }

void UsbHidPultInput::setLastError(const char* msg) {
  if (!msg) msg = "";
  strlcpy(last_error_, msg, sizeof(last_error_));
}

void UsbHidPultInput::resetMappingDefaults() {
  mapping_ = HidMappingConfig{};
  mapping_.deadzone = kPultDeadzone;
  mapping_.invert_throttle = true;
}

void UsbHidPultInput::calibrateNeutral() {
  mapping_.axis_center = static_cast<int>(raw_axes_.y);
  if (mapping_.axis_center <= 0) mapping_.axis_center = 127;
}

void UsbHidPultInput::applyNormalizedFromRaw() {
  steering_ = normalizeHidAxis(hidRawAxisValue(raw_axes_, mapping_.steering_axis), mapping_,
                               mapping_.invert_steering);
  throttle_ = normalizeHidAxis(hidRawAxisValue(raw_axes_, mapping_.throttle_axis), mapping_,
                               mapping_.invert_throttle);
  aux1_ = normalizeHidAxis(hidRawAxisValue(raw_axes_, mapping_.aux1_axis), mapping_, false);
  aux2_ = normalizeHidAxis(hidRawAxisValue(raw_axes_, mapping_.aux2_axis), mapping_, false);
}

void UsbHidPultInput::parseGenericReport(const uint8_t* data, const size_t len) {
  if (!data || len == 0) return;
  auto readByte = [&](const uint8_t idx) -> int32_t {
    return idx < len ? static_cast<int32_t>(data[idx]) : 0;
  };
  raw_axes_.x = readByte(mapping_.byte_x);
  raw_axes_.y = readByte(mapping_.byte_y);
  raw_axes_.z = readByte(mapping_.byte_z);
  raw_axes_.rx = readByte(mapping_.byte_rx);
  raw_axes_.ry = readByte(mapping_.byte_ry);
  raw_axes_.rz = readByte(mapping_.byte_rz);
  applyNormalizedFromRaw();
}

void UsbHidPultInput::syncFromBackend(const uint32_t nowMs) {
  UsbHidBackend& backend = usbHidBackendInstance();
  if (!backend.isHostEnabled()) {
    setLastError(backend.lastError());
    return;
  }
  setLastError(backend.lastError());
  if (backend.hasFreshReport(nowMs)) {
    const uint8_t* data = backend.lastReportData();
    const size_t len = backend.lastReportLen();
    if (data && len > 0) {
      parseGenericReport(data, len);
      bytesToHex(data, len, last_report_hex_, sizeof(last_report_hex_));
      last_input_ms_ = nowMs;
    }
  }
}

bool UsbHidPultInput::usbHidCompiled() const { return usbHidPultCompiled(); }

bool UsbHidPultInput::usbHostEnabled() const { return usbHidBackendInstance().isHostEnabled(); }

bool UsbHidPultInput::begin() {
  resetMappingDefaults();
  UsbHidBackend& backend = usbHidBackendInstance();
  if (!backend.begin()) {
    setLastError(backend.lastError());
    return false;
  }
  setLastError(backend.lastError());
  return true;
}

void UsbHidPultInput::update(const uint32_t nowMs) {
  UsbHidBackend& backend = usbHidBackendInstance();
  backend.update(nowMs);
  syncFromBackend(nowMs);
}

bool UsbHidPultInput::isSupported() const { return usbHidBackendInstance().isSupported(); }

bool UsbHidPultInput::isConnected() const {
  const UsbHidBackend& backend = usbHidBackendInstance();
  return backend.isSupported() && backend.isHostEnabled() && backend.isDeviceConnected();
}

bool UsbHidPultInput::hasFreshInput(const uint32_t nowMs) const {
  if (!isConnected()) return false;
  return usbHidBackendInstance().hasFreshReport(nowMs);
}

int16_t UsbHidPultInput::throttle() const { return throttle_; }
int16_t UsbHidPultInput::steering() const { return steering_; }
int16_t UsbHidPultInput::aux1() const { return aux1_; }
int16_t UsbHidPultInput::aux2() const { return aux2_; }

const char* UsbHidPultInput::status() const { return usbHidBackendInstance().status(); }

void UsbHidPultInput::appendDiagnostics(JsonObject obj, const uint32_t nowMs) const {
  const UsbHidBackend& backend = usbHidBackendInstance();
  obj["implementation"] = backend.implementationName();
  obj["backend"] = backend.backendName();
  obj["backend_version"] = backend.backendVersion();
  obj["build_env"] = usbHidBackendEnvName();
  obj["usb_hid_compiled"] = usbHidPultCompiled();
  obj["usb_host_enabled"] = backend.isHostEnabled();
  obj["host_enabled"] = backend.isHostEnabled();
  obj["last_error"] = last_error_[0] ? last_error_ : backend.lastError();
  obj["vid"] = String("0x") + String(backend.vid(), HEX);
  obj["pid"] = String("0x") + String(backend.pid(), HEX);
  obj["manufacturer"] = backend.manufacturer();
  obj["product"] = backend.product();
  obj["report_len"] = backend.lastReportLen();
  obj["report_count"] = backend.reportCount();
  obj["parse_error_count"] = backend.parseErrorCount();
  obj["disconnect_count"] = backend.disconnectCount();
  obj["last_report_ms"] = last_input_ms_;
  obj["input_age_ms"] = last_input_ms_ > 0 ? nowMs - last_input_ms_ : 0;
  obj["last_report_hex"] = last_report_hex_;
  backend.appendHostDiagnostics(obj);
  obj["diagnosis"] = backend.diagnosis();
  JsonObject axes = obj["axes_raw"].to<JsonObject>();
  hidRawAxesToJson(raw_axes_, axes);
  JsonObject norm = obj["normalized"].to<JsonObject>();
  norm["throttle"] = throttle_;
  norm["steering"] = steering_;
  norm["aux1"] = aux1_;
  norm["aux2"] = aux2_;
  JsonObject map = obj["mapping"].to<JsonObject>();
  hidMappingToJson(mapping_, map);
}
