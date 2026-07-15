#include "usb_hid_host_driver.h"

#include "hardware_config.h"
#include "usb_hid_backend.h"
#include "usb_hid_pult_config.h"

namespace {
UsbHidHostDriver g_host_driver;

void hexPreview(const uint8_t* data, size_t len, char* out, size_t out_len) {
  if (!out || out_len == 0) return;
  out[0] = '\0';
  const size_t max_bytes = (out_len - 1) / 3;
  const size_t n = len < max_bytes ? len : max_bytes;
  size_t pos = 0;
  for (size_t i = 0; i < n; ++i) {
    pos += snprintf(out + pos, out_len - pos, "%02x%s", data[i], (i + 1 < n) ? " " : "");
    if (pos >= out_len - 1) break;
  }
}
}  // namespace

UsbHidHostDriver& usbHidHostDriverInstance() { return g_host_driver; }

void UsbHidHostDriver::update(const uint32_t nowMs) {
  if (!usbHidPultCompiled()) return;
  usbHidBackendInstance().update(nowMs);
}

bool UsbHidHostDriver::isHostStackRunning() const {
  if (!usbHidPultCompiled()) return false;
  return usbHidBackendInstance().isHostEnabled();
}

void UsbHidHostDriver::resetReportCount() {
  if (!usbHidPultCompiled()) return;
  usbHidBackendInstance().resetReportCount();
}

void UsbHidHostDriver::resetHostStats() {
  if (!usbHidPultCompiled()) return;
  usbHidBackendInstance().resetHostStats();
}

void UsbHidHostDriver::fillHostStatusJson(JsonDocument& doc) const {
  doc["env"] = usbHidBackendEnvName();
  doc["compiled"] = usbHidPultCompiled();
  doc["enabled"] = usbHidPultCompiled() && usbHidBackendInstance().isHostEnabled();
  doc["backend"] = usbHidBackendSelectedName();
  doc["backend_version"] = usbHidPultCompiled() ? usbHidBackendInstance().backendVersion() : "n/a";
  doc["connected"] = usbHidPultCompiled() && usbHidBackendInstance().isDeviceConnected();
  doc["control_allowed"] = false;
  doc["detection_phase_only"] = kPultDetectionPhaseOnly;

  JsonObject device = doc["device"].to<JsonObject>();
  JsonObject events = doc["events"].to<JsonObject>();
  if (!usbHidPultCompiled()) {
    device["vid"] = "";
    device["pid"] = "";
    device["manufacturer"] = "";
    device["product"] = "";
    events["usb_connect"] = 0;
    events["usb_disconnect"] = 0;
    events["device_connected"] = 0;
    events["hid_reports"] = 0;
    doc["diagnosis"] = "stub_build";
    doc["last_error"] = "usb_host_not_available";
    doc["last_report_hex"] = "";
    return;
  }

  const UsbHidBackend& b = usbHidBackendInstance();
  char vid[8] = "";
  char pid[8] = "";
  if (b.vid()) snprintf(vid, sizeof(vid), "%04x", b.vid());
  if (b.pid()) snprintf(pid, sizeof(pid), "%04x", b.pid());
  device["vid"] = vid;
  device["pid"] = pid;
  device["manufacturer"] = b.manufacturer() ? b.manufacturer() : "";
  device["product"] = b.product() ? b.product() : "";

  JsonDocument diagDoc;
  JsonObject diag = diagDoc.to<JsonObject>();
  b.appendHostDiagnostics(diag);
  events["usb_connect"] = diag["usb_connect_event_count"] | 0;
  events["usb_disconnect"] = diag["usb_disconnect_event_count"] | 0;
  events["device_connected"] = diag["device_connected_event_count"] | 0;
  events["hid_reports"] = diag["hid_report_callback_count"] | 0;

  for (JsonPair kv : diag) {
    doc[kv.key().c_str()] = kv.value();
  }
  doc["diagnosis"] = b.diagnosis();
  doc["last_error"] = b.lastError();
}

void UsbHidHostDriver::fillStatus(PultInputStatus& st, const uint32_t nowMs) const {
  st.control_allowed = false;
  st.detection_phase_only = kPultDetectionPhaseOnly;
  st.interface_name = "usb_hid";
  st.driver = "usb_hid";

  if (!usbHidPultCompiled()) {
    st.available = false;
    st.connected = false;
    st.host_power = "off";
    st.vbus_known = false;
    st.vbus_present = false;
    st.last_error = "usb_host_not_available";
    return;
  }

  const UsbHidBackend& b = usbHidBackendInstance();
  st.available = b.isSupported();
  st.connected = b.isDeviceConnected() && b.hasFreshReport(nowMs);
  st.report_count = b.reportCount();
  st.last_report_ms = b.lastReportMs();
  st.last_seen_ms = st.last_report_ms;
  st.input_age_ms = st.last_report_ms > 0 ? nowMs - st.last_report_ms : 0;
  st.last_report_size = b.lastReportLen();
  st.axis_count = b.axisCount();
  st.button_count = b.buttonCount();
  st.hat_count = b.hatCount();
  st.host_power = b.hostPowerState();
  st.vbus_known = b.vbusKnown();
  st.vbus_present = b.vbusPresent();
  st.device_vid = b.vid();
  st.device_pid = b.pid();
  st.manufacturer = b.manufacturer();
  st.product = b.product();
  st.last_error = b.lastError();
  if (!st.connected && b.isHostEnabled() && !b.isDeviceConnected()) {
    if (!st.last_error || !st.last_error[0]) st.last_error = "device_not_attached";
  }
  hexPreview(b.lastReportData(), b.lastReportLen(), st.last_report_hex_preview,
             sizeof(st.last_report_hex_preview));
}
