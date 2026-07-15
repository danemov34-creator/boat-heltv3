#include "usb_hid_host_diagnostics.h"

#include <cstring>

const char* usbHostDiagnosisFromState(const bool compiled, const bool host_begin_ok,
                                      const bool host_enabled, const bool connected,
                                      const uint32_t usb_connect_events,
                                      const uint32_t hid_interface_found,
                                      const uint32_t hid_report_callbacks, const char* last_error) {
  if (!compiled) return "stub_build";
  if (!host_begin_ok || !host_enabled) {
    if (last_error && last_error[0]) return "backend_error";
    return "host_not_enabled";
  }
  if (last_error && last_error[0] &&
      (strstr(last_error, "init_failed") || strstr(last_error, "install") ||
       strstr(last_error, "register"))) {
    return "backend_error";
  }
  if (hid_report_callbacks > 0 || connected) return "reports_ok";
  if (hid_interface_found > 0) return "hid_seen_no_reports";
  if (usb_connect_events > 0) return "device_seen_no_hid";
  if (usb_connect_events == 0 && host_begin_ok && millis() > 30000) return "vbus_seen_no_data";
  return "host_ok_no_device";
}

void usbHostAppendDiagnosisFields(JsonObject obj, const bool compiled, const bool host_begin_ok,
                                  const bool host_enabled, const bool connected,
                                  const uint32_t usb_connect_events,
                                  const uint32_t hid_interface_found,
                                  const uint32_t hid_report_callbacks, const char* last_error) {
  obj["diagnosis"] = usbHostDiagnosisFromState(
      compiled, host_begin_ok, host_enabled, connected, usb_connect_events, hid_interface_found,
      hid_report_callbacks, last_error);
}
