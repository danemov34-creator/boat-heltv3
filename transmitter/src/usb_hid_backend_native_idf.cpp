#include "usb_hid_backend.h"

#include "usb_hid_host_diagnostics.h"
#include "usb_hid_pult_config.h"

#if ENABLE_USB_HID_PULT && USB_HID_BACKEND_NATIVE_IDF

#include <usb/usb_host.h>

namespace {

class UsbHidBackendNativeIdf : public UsbHidBackend {
 public:
  bool begin() override {
#if defined(__has_include)
#if __has_include("usb/hid_host.h")
    headers_available_ = true;
#else
    headers_available_ = false;
#endif
#else
    headers_available_ = false;
#endif
    if (!headers_available_) {
      strlcpy(status_, "native_idf_headers_unavailable", sizeof(status_));
      strlcpy(last_error_, "ESP-IDF usb/hid_host.h not available in Arduino framework",
              sizeof(last_error_));
      return true;
    }
    strlcpy(status_, "native_idf_not_implemented", sizeof(status_));
    strlcpy(last_error_, "Native IDF HID host compile probe only", sizeof(last_error_));
    return true;
  }

  void update(const uint32_t) override {}

  bool isSupported() const override { return false; }
  bool isHostEnabled() const override { return false; }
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

  const char* backendName() const override { return "native_idf"; }
  const char* backendVersion() const override { return "probe"; }
  const char* implementationName() const override { return usbHidImplementationName(); }
  const char* status() const override { return status_; }
  const char* lastError() const override { return last_error_; }

  const char* diagnosis() const override { return "stub_build"; }

  void appendHostDiagnostics(JsonObject obj) const override {
    obj["host_begin_ok"] = false;
    obj["host_task_running"] = false;
    obj["usb_connect_event_count"] = 0;
    obj["last_error"] = last_error_;
    usbHostAppendDiagnosisFields(obj, true, false, false, false, 0, 0, 0, last_error_);
  }

  void resetHostStats() override {}

 private:
  bool headers_available_ = false;
  uint8_t report_[1] = {0};
  char status_[64] = "native_idf_headers_unavailable";
  char last_error_[96] = "";
};

UsbHidBackendNativeIdf g_backend;
}  // namespace

UsbHidBackend& usbHidBackendInstance() { return g_backend; }

#endif  // NATIVE_IDF backend
