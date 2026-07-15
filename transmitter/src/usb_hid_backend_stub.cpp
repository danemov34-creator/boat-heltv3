#include "usb_hid_backend.h"

#include "hardware_config.h"
#include "usb_hid_host_diagnostics.h"
#include "usb_hid_pult_config.h"

#if !ENABLE_USB_HID_PULT || USB_HID_BACKEND_STUB

namespace {

class UsbHidBackendStub : public UsbHidBackend {
 public:
  bool begin() override {
    host_enabled_ = false;
    strlcpy(status_, "usb_host_not_enabled", sizeof(status_));
#if ENABLE_USB_HID_PULT && USB_HID_BACKEND_STUB
    strlcpy(last_error_, "USB HID backend is stub in this build", sizeof(last_error_));
#else
    strlcpy(last_error_, "USB HID Host is not enabled in this build (ENABLE_USB_HID_PULT=0)",
            sizeof(last_error_));
#endif
    return true;
  }

  void update(const uint32_t) override {}

  bool isSupported() const override { return false; }
  bool isHostEnabled() const override { return host_enabled_; }
  bool isDeviceConnected() const override { return false; }
  bool hasFreshReport(const uint32_t) const override { return false; }

  const uint8_t* lastReportData() const override { return report_; }
  size_t lastReportLen() const override { return 0; }
  uint32_t reportCount() const override { return 0; }
  void resetReportCount() override {}
  uint32_t parseErrorCount() const override { return 0; }
  uint32_t disconnectCount() const override { return 0; }
  uint32_t lastReportMs() const override { return 0; }
  uint8_t axisCount() const override { return 0; }
  uint8_t buttonCount() const override { return 0; }
  uint8_t hatCount() const override { return 0; }
  const char* hostPowerState() const override { return "off"; }
  bool vbusKnown() const override { return false; }
  bool vbusPresent() const override { return false; }
  void lastReportHexPreview(char* out, const size_t out_len) const override {
    if (out && out_len) out[0] = '\0';
  }

  uint16_t vid() const override { return 0; }
  uint16_t pid() const override { return 0; }
  const char* manufacturer() const override { return ""; }
  const char* product() const override { return ""; }

  const char* backendName() const override { return "stub"; }
  const char* backendVersion() const override { return "n/a"; }
  const char* implementationName() const override { return usbHidImplementationName(); }
  const char* status() const override { return status_; }
  const char* lastError() const override { return last_error_; }

  const char* diagnosis() const override { return "stub_build"; }

  void appendHostDiagnostics(JsonObject obj) const override {
    obj["host_begin_ok"] = false;
    obj["host_task_running"] = false;
    obj["usb_connect_event_count"] = 0;
    obj["usb_disconnect_event_count"] = 0;
    obj["device_connected_event_count"] = 0;
    obj["device_address_assigned_count"] = 0;
    obj["device_info_count"] = 0;
    obj["hid_interface_found_count"] = 0;
    obj["hid_interface_claimed_count"] = 0;
    obj["hid_report_callback_count"] = 0;
    obj["raw_report_count"] = 0;
    obj["zero_len_report_count"] = 0;
    obj["report_overflow_count"] = 0;
    obj["last_usb_event"] = "n/a";
    obj["last_usb_event_ms"] = 0;
    obj["last_device_event"] = "n/a";
    obj["last_device_event_ms"] = 0;
    obj["last_backend_error"] = last_error_;
    obj["last_backend_error_ms"] = 0;
    obj["host_power"] = "off";
    obj["vbus_present"] = nullptr;
    obj["last_report_hex"] = "";
    obj["last_error"] = last_error_;
    usbHostAppendDiagnosisFields(obj, usbHidPultCompiled(), false, false, false, 0, 0, 0,
                                 last_error_);
  }

  void resetHostStats() override {}

 private:
  bool host_enabled_ = false;
  uint8_t report_[1] = {0};
  char status_[64] = "usb_host_not_enabled";
  char last_error_[96] = "";
};

UsbHidBackendStub g_backend;
}  // namespace

UsbHidBackend& usbHidBackendInstance() { return g_backend; }

#endif  // stub backend
