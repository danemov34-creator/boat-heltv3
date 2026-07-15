#include "usb_hid_backend.h"

#include <cstring>

#include "hardware_config.h"
#include "usb_hid_host_diagnostics.h"
#include "usb_hid_pult_config.h"
#include "usb_host_event_log.h"

#if ENABLE_USB_HID_PULT && USB_HID_BACKEND_ESPUSBHOST

#include "EspUsbHost.h"

namespace {

constexpr size_t kMaxReportBytes = 64;

void parseHidReportDescriptor(const uint8_t* desc, const size_t len, uint8_t& axes, uint8_t& buttons,
                              uint8_t& hats) {
  axes = buttons = hats = 0;
  if (!desc || len < 2) return;
  uint8_t usage_page = 0;
  uint8_t report_count = 0;
  bool button_page = false;
  for (size_t i = 0; i < len;) {
    const uint8_t prefix = desc[i++];
    if (prefix == 0xFE) {
      if (i + 1 >= len) break;
      const uint8_t data_len = desc[i + 1];
      i += 2 + data_len;
      continue;
    }
    uint8_t size = prefix & 0x03;
    if (size == 3) size = 4;
    const uint8_t type = (prefix >> 2) & 0x03;
    const uint8_t tag = (prefix >> 4) & 0x0F;
    if (i + size > len) break;
    uint32_t data = 0;
    for (uint8_t s = 0; s < size; ++s) data |= static_cast<uint32_t>(desc[i++]) << (8 * s);

    if (type == 1 && tag == 0) {
      usage_page = static_cast<uint8_t>(data & 0xFF);
      button_page = (usage_page == 0x09);
    }
    if (type == 2 && tag == 0 && usage_page == 0x01) {
      const uint8_t usage = static_cast<uint8_t>(data & 0xFF);
      if (usage >= 0x30 && usage <= 0x35) ++axes;
      if (usage == 0x39) ++hats;
    }
    if (type == 1 && tag == 9 && button_page) {
      report_count = static_cast<uint8_t>(data & 0xFF);
      if (report_count > buttons) buttons = report_count;
    }
  }
  if (axes == 0 && buttons == 0) {
    axes = 4;
    buttons = 16;
  }
}

class HidJoystickEspHost : public EspUsbHost {
 public:
  UsbHidBackend* owner = nullptr;

  bool host_begin_ok = false;
  bool host_task_running = false;
  bool device_connected = false;
  bool transfer_ready = false;
  uint8_t interval_ms = 10;
  unsigned long last_poll_ms = 0;
  uint32_t last_report_ms = 0;
  uint16_t vid_ = 0;
  uint16_t pid_ = 0;
  char status_[64] = "host_init";
  char last_error_[96] = "";
  char last_usb_event_[48] = "";
  char last_device_event_[48] = "";
  char last_backend_error_[96] = "";
  uint32_t last_usb_event_ms_ = 0;
  uint32_t last_device_event_ms_ = 0;
  uint32_t last_backend_error_ms_ = 0;
  char last_diagnosis_[32] = "host_init";
  char prev_diagnosis_[32] = "";

  uint32_t usb_connect_event_count_ = 0;
  uint32_t usb_disconnect_event_count_ = 0;
  uint32_t device_connected_event_count_ = 0;
  uint32_t device_address_assigned_count_ = 0;
  uint32_t device_info_count_ = 0;
  uint32_t hid_interface_found_count_ = 0;
  uint32_t hid_interface_claimed_count_ = 0;
  uint32_t hid_report_callback_count_ = 0;
  uint32_t raw_report_count_ = 0;
  uint32_t zero_len_report_count_ = 0;
  uint32_t report_overflow_count_ = 0;

  uint8_t report_[kMaxReportBytes] = {};
  size_t report_len_ = 0;
  uint32_t report_count_ = 0;
  uint32_t parse_error_count_ = 0;
  uint32_t disconnect_count_ = 0;
  uint8_t axis_count_ = 0;
  uint8_t button_count_ = 0;
  uint8_t hat_count_ = 0;

  void noteUsbEvent(const char* name) {
    if (!name) return;
    strlcpy(last_usb_event_, name, sizeof(last_usb_event_));
    last_usb_event_ms_ = millis();
  }

  void noteDeviceEvent(const char* name) {
    if (!name) return;
    strlcpy(last_device_event_, name, sizeof(last_device_event_));
    last_device_event_ms_ = millis();
  }

  void noteBackendError(const char* err) {
    if (!err || !err[0]) return;
    strlcpy(last_backend_error_, err, sizeof(last_backend_error_));
    strlcpy(last_error_, err, sizeof(last_error_));
    last_backend_error_ms_ = millis();
    usbHostLogWarn(err);
  }

  void refreshDiagnosis() {
    const char* d = usbHostDiagnosisFromState(
        true, host_begin_ok, host_begin_ok, device_connected && report_count_ > 0,
        usb_connect_event_count_, hid_interface_found_count_, hid_report_callback_count_,
        last_backend_error_[0] ? last_backend_error_ : last_error_);
    if (strcmp(d, prev_diagnosis_) != 0) {
      strlcpy(prev_diagnosis_, last_diagnosis_, sizeof(prev_diagnosis_));
      strlcpy(last_diagnosis_, d, sizeof(last_diagnosis_));
      if (prev_diagnosis_[0]) usbHostLogInfo("usb_hid_diagnosis_changed");
    }
  }

  static void configWalk(HidJoystickEspHost* self, const usb_config_desc_t* config_desc) {
    const uint8_t* p = &config_desc->val[0];
    uint8_t bLength = 0;
    for (int i = 0; i < config_desc->wTotalLength; i += bLength, p += bLength) {
      bLength = *p;
      if ((i + bLength) <= config_desc->wTotalLength) {
        const uint8_t bDescriptorType = *(p + 1);
        self->onConfig(bDescriptorType, p);
      } else {
        return;
      }
    }
  }

  static void clientEventCallback(const usb_host_client_event_msg_t* eventMsg, void* arg) {
    auto* self = static_cast<HidJoystickEspHost*>(arg);
    if (!self || !eventMsg) return;

    esp_err_t err = ESP_OK;
    switch (eventMsg->event) {
      case USB_HOST_CLIENT_EVENT_NEW_DEV:
        ++self->usb_connect_event_count_;
        self->noteUsbEvent("usb_connect");
        ++self->device_address_assigned_count_;
        ++self->device_connected_event_count_;
        self->noteDeviceEvent("device_connected");
        usbHostLogInfo("usb_device_connected");

        err = usb_host_device_open(self->clientHandle, eventMsg->new_dev.address, &self->deviceHandle);
        if (err != ESP_OK) {
          self->noteBackendError("device_open_failed");
          break;
        }

        {
          usb_device_info_t dev_info{};
          err = usb_host_device_info(self->deviceHandle, &dev_info);
          if (err == ESP_OK) {
            ++self->device_info_count_;
            self->noteDeviceEvent("device_info");
          }
        }

        {
          const usb_config_desc_t* config_desc = nullptr;
          err = usb_host_get_active_config_descriptor(self->deviceHandle, &config_desc);
          if (err == ESP_OK && config_desc) {
            configWalk(self, config_desc);
          } else {
            self->noteBackendError("config_desc_failed");
          }
        }
        break;

      case USB_HOST_CLIENT_EVENT_DEV_GONE:
        ++self->usb_disconnect_event_count_;
        self->noteUsbEvent("usb_disconnect");
        self->noteDeviceEvent("device_disconnected");
        usbHostLogInfo("usb_device_disconnected");
        self->markDisconnected("dev_gone");
        break;

      default:
        break;
    }
    self->refreshDiagnosis();
  }

  bool beginHost() {
    const usb_host_config_t config = {.intr_flags = ESP_INTR_FLAG_LEVEL1};
    esp_err_t err = usb_host_install(&config);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
      snprintf(last_error_, sizeof(last_error_), "host_install_%x", err);
      noteBackendError(last_error_);
      host_begin_ok = false;
      usbHostLogWarn("usb_host_begin_failed");
      return false;
    }

    const usb_host_client_config_t client_config = {
        .is_synchronous = false,
        .max_num_event_msg = 5,
        .async = {.client_event_callback = &HidJoystickEspHost::clientEventCallback,
                  .callback_arg = this},
    };
    err = usb_host_client_register(&client_config, &clientHandle);
    if (err != ESP_OK) {
      snprintf(last_error_, sizeof(last_error_), "client_register_%x", err);
      noteBackendError(last_error_);
      host_begin_ok = false;
      usbHostLogWarn("usb_host_begin_failed");
      return false;
    }

    host_begin_ok = true;
    host_task_running = true;
    strlcpy(status_, "host_ready", sizeof(status_));
    last_error_[0] = '\0';
    usbHostLogInfo("usb_host_begin_ok");
    refreshDiagnosis();
    return true;
  }

  void updateHost() {
    if (!host_begin_ok) return;
    EspUsbHost::task();
    host_task_running = true;
    if (!transfer_ready || usbTransfer == nullptr) return;
    const unsigned long now = millis();
    if ((now - last_poll_ms) < interval_ms) return;
    last_poll_ms = now;
    usbTransfer->num_bytes = usbTransfer->data_buffer_size;
    const esp_err_t err = usb_host_transfer_submit(usbTransfer);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE && err != ESP_ERR_NOT_FINISHED) {
      ++parse_error_count_;
      snprintf(last_error_, sizeof(last_error_), "submit_%x", err);
      noteBackendError(last_error_);
      usbHostLogWarn("usb_hid_parse_error");
    }
  }

  void readDeviceIds() {
    if (!deviceHandle) return;
    const usb_device_desc_t* dev_desc = nullptr;
    if (usb_host_get_device_descriptor(deviceHandle, &dev_desc) != ESP_OK || !dev_desc) return;
    vid_ = dev_desc->idVendor;
    pid_ = dev_desc->idProduct;
    ++device_info_count_;
  }

  void onConfig(const uint8_t bDescriptorType, const uint8_t* p) override {
    switch (bDescriptorType) {
      case USB_B_DESCRIPTOR_TYPE_DEVICE:
        readDeviceIds();
        break;
      case USB_B_DESCRIPTOR_TYPE_INTERFACE: {
        const usb_intf_desc_t* intf = reinterpret_cast<const usb_intf_desc_t*>(p);
        if (intf->bInterfaceClass != USB_CLASS_HID) return;
        ++hid_interface_found_count_;
        noteDeviceEvent("hid_interface_found");
        const esp_err_t err = usb_host_interface_claim(clientHandle, deviceHandle,
                                                       intf->bInterfaceNumber, intf->bAlternateSetting);
        if (err != ESP_OK) {
          snprintf(last_error_, sizeof(last_error_), "claim_if_%u_err_%x", intf->bInterfaceNumber, err);
          noteBackendError(last_error_);
        } else {
          ++hid_interface_claimed_count_;
          noteDeviceEvent("hid_interface_claimed");
          device_connected = true;
          strlcpy(status_, "OK", sizeof(status_));
          last_error_[0] = '\0';
          if (axis_count_ == 0) {
            axis_count_ = 4;
            button_count_ = 16;
          }
        }
        break;
      }
      case 0x22:
        parseHidReportDescriptor(p, 64, axis_count_, button_count_, hat_count_);
        break;
      case USB_B_DESCRIPTOR_TYPE_ENDPOINT:
        if (usbTransfer != nullptr) return;
        const usb_ep_desc_t* endpoint = reinterpret_cast<const usb_ep_desc_t*>(p);
        if ((endpoint->bmAttributes & USB_BM_ATTRIBUTES_XFERTYPE_MASK) != USB_BM_ATTRIBUTES_XFER_INT)
          return;
        if ((endpoint->bEndpointAddress & USB_B_ENDPOINT_ADDRESS_EP_DIR_MASK) == 0) return;

        const size_t packet_size = endpoint->wMaxPacketSize > 0 ? endpoint->wMaxPacketSize : 8;
        const size_t alloc_size = packet_size > kMaxReportBytes ? kMaxReportBytes : packet_size;
        if (alloc_size == 0) return;

        esp_err_t err = usb_host_transfer_alloc(alloc_size, 0, &usbTransfer);
        if (err != ESP_OK || usbTransfer == nullptr) {
          snprintf(last_error_, sizeof(last_error_), "transfer_alloc_%x", err);
          noteBackendError(last_error_);
          return;
        }
        usbTransfer->device_handle = deviceHandle;
        usbTransfer->bEndpointAddress = endpoint->bEndpointAddress;
        usbTransfer->callback = &HidJoystickEspHost::transferDone;
        usbTransfer->context = this;
        interval_ms = endpoint->bInterval > 0 ? endpoint->bInterval : 10;
        transfer_ready = true;
        readDeviceIds();
        break;
    }
    refreshDiagnosis();
  }

  static void transferDone(usb_transfer_t* transfer) {
    auto* self = static_cast<HidJoystickEspHost*>(transfer->context);
    if (!self || !self->owner) return;

    ++self->hid_report_callback_count_;
    if (transfer->status != USB_TRANSFER_STATUS_COMPLETED || transfer->actual_num_bytes == 0) {
      if (transfer->actual_num_bytes == 0) ++self->zero_len_report_count_;
      if (transfer->status == USB_TRANSFER_STATUS_NO_DEVICE ||
          transfer->status == USB_TRANSFER_STATUS_CANCELED) {
        self->markDisconnected("device_gone");
      } else if (transfer->status != USB_TRANSFER_STATUS_COMPLETED) {
        ++self->parse_error_count_;
        usbHostLogWarn("usb_hid_parse_error");
      }
      self->refreshDiagnosis();
      return;
    }

    if (transfer->actual_num_bytes > kMaxReportBytes) ++self->report_overflow_count_;
    const size_t n = transfer->actual_num_bytes > kMaxReportBytes ? kMaxReportBytes
                                                                    : transfer->actual_num_bytes;
    memcpy(self->report_, transfer->data_buffer, n);
    self->report_len_ = n;
    self->last_report_ms = millis();
    ++self->report_count_;
    ++self->raw_report_count_;
    self->device_connected = true;
    strlcpy(self->status_, "OK", sizeof(self->status_));
    usbHostLogInfo("usb_hid_report_received");
    self->refreshDiagnosis();
  }

  void markDisconnected(const char* reason) {
    if (!device_connected && !transfer_ready) return;
    device_connected = false;
    transfer_ready = false;
    ++disconnect_count_;
    strlcpy(status_, "disconnected", sizeof(status_));
    if (reason) snprintf(last_error_, sizeof(last_error_), "%s", reason);
    usbHostLogInfo("usb_device_disconnected");
    refreshDiagnosis();
  }

  void resetStats() {
    usb_connect_event_count_ = 0;
    usb_disconnect_event_count_ = 0;
    device_connected_event_count_ = 0;
    device_address_assigned_count_ = 0;
    device_info_count_ = 0;
    hid_interface_found_count_ = 0;
    hid_interface_claimed_count_ = 0;
    hid_report_callback_count_ = 0;
    raw_report_count_ = 0;
    zero_len_report_count_ = 0;
    report_overflow_count_ = 0;
    report_count_ = 0;
    report_len_ = 0;
    parse_error_count_ = 0;
    last_usb_event_[0] = '\0';
    last_device_event_[0] = '\0';
    last_backend_error_[0] = '\0';
    last_usb_event_ms_ = 0;
    last_device_event_ms_ = 0;
    last_backend_error_ms_ = 0;
    refreshDiagnosis();
  }
};

HidJoystickEspHost g_host;

class UsbHidBackendEspUsbHost : public UsbHidBackend {
 public:
  bool begin() override {
    g_host.owner = this;
    if (!g_host.beginHost()) {
      strlcpy(status_, "host_init_failed", sizeof(status_));
      strlcpy(last_error_, g_host.last_error_, sizeof(last_error_));
      usbHostLogWarn("usb_host_begin_failed");
      return false;
    }
    host_enabled_ = true;
    strlcpy(status_, "no_usb_device", sizeof(status_));
    last_error_[0] = '\0';
    if (g_host.usb_connect_event_count_ == 0) usbHostLogInfo("usb_hid_no_device");
    return true;
  }

  void update(const uint32_t nowMs) override {
    g_host.updateHost();
    if (host_enabled_ && g_host.device_connected && g_host.last_report_ms > 0 &&
        (nowMs - g_host.last_report_ms) > kPultInputTimeoutMs * 2) {
      g_host.markDisconnected("report_timeout");
    }
    if (host_enabled_ && !g_host.device_connected && strcmp(status_, "OK") == 0) {
      strlcpy(status_, "no_usb_device", sizeof(status_));
    }
    if (g_host.device_connected && g_host.last_report_ms > 0) {
      strlcpy(status_, g_host.status_, sizeof(status_));
    }
    g_host.refreshDiagnosis();
  }

  bool isSupported() const override { return host_enabled_; }
  bool isHostEnabled() const override { return host_enabled_; }
  bool isDeviceConnected() const override { return host_enabled_ && g_host.device_connected; }
  bool hasFreshReport(const uint32_t nowMs) const override {
    return isDeviceConnected() && g_host.last_report_ms > 0 &&
           (nowMs - g_host.last_report_ms) < kPultInputTimeoutMs;
  }

  const uint8_t* lastReportData() const override { return g_host.report_; }
  size_t lastReportLen() const override { return g_host.report_len_; }
  uint32_t reportCount() const override { return g_host.report_count_; }
  void resetReportCount() override { g_host.report_count_ = 0; g_host.raw_report_count_ = 0; }
  uint32_t parseErrorCount() const override { return g_host.parse_error_count_; }
  uint32_t disconnectCount() const override { return g_host.disconnect_count_; }
  uint32_t lastReportMs() const override { return g_host.last_report_ms; }
  uint8_t axisCount() const override { return g_host.axis_count_; }
  uint8_t buttonCount() const override { return g_host.button_count_; }
  uint8_t hatCount() const override { return g_host.hat_count_; }
  const char* hostPowerState() const override {
    if (!host_enabled_) return "off";
    if (g_host.device_connected || g_host.usb_connect_event_count_ > 0) return "on";
    return "unknown";
  }
  bool vbusKnown() const override {
    return g_host.usb_connect_event_count_ > 0 || g_host.device_connected;
  }
  bool vbusPresent() const override {
    return g_host.usb_connect_event_count_ > 0 || g_host.device_connected;
  }
  void lastReportHexPreview(char* out, const size_t out_len) const override {
    if (!out || out_len == 0) return;
    out[0] = '\0';
    const size_t n = g_host.report_len_ < 8 ? g_host.report_len_ : 8;
    size_t pos = 0;
    for (size_t i = 0; i < n; ++i) {
      pos += snprintf(out + pos, out_len - pos, "%02x%s", g_host.report_[i], (i + 1 < n) ? " " : "");
    }
  }

  uint16_t vid() const override { return g_host.vid_; }
  uint16_t pid() const override { return g_host.pid_; }
  const char* manufacturer() const override { return manufacturer_; }
  const char* product() const override { return product_; }

  const char* backendName() const override { return "espusbhost"; }
  const char* backendVersion() const override { return "1.0.1"; }
  const char* implementationName() const override { return usbHidImplementationName(); }
  const char* status() const override { return status_; }
  const char* lastError() const override {
    if (last_error_[0]) return last_error_;
    if (g_host.last_backend_error_[0]) return g_host.last_backend_error_;
    return g_host.last_error_;
  }

  const char* diagnosis() const override { return g_host.last_diagnosis_; }

  void appendHostDiagnostics(JsonObject obj) const override {
    obj["host_begin_ok"] = g_host.host_begin_ok;
    obj["host_task_running"] = g_host.host_task_running;
    obj["usb_connect_event_count"] = g_host.usb_connect_event_count_;
    obj["usb_disconnect_event_count"] = g_host.usb_disconnect_event_count_;
    obj["device_connected_event_count"] = g_host.device_connected_event_count_;
    obj["device_address_assigned_count"] = g_host.device_address_assigned_count_;
    obj["device_info_count"] = g_host.device_info_count_;
    obj["hid_interface_found_count"] = g_host.hid_interface_found_count_;
    obj["hid_interface_claimed_count"] = g_host.hid_interface_claimed_count_;
    obj["hid_report_callback_count"] = g_host.hid_report_callback_count_;
    obj["raw_report_count"] = g_host.raw_report_count_;
    obj["zero_len_report_count"] = g_host.zero_len_report_count_;
    obj["report_overflow_count"] = g_host.report_overflow_count_;
    obj["last_usb_event"] = g_host.last_usb_event_;
    obj["last_usb_event_ms"] = g_host.last_usb_event_ms_;
    obj["last_device_event"] = g_host.last_device_event_;
    obj["last_device_event_ms"] = g_host.last_device_event_ms_;
    obj["last_backend_error"] = g_host.last_backend_error_;
    obj["last_backend_error_ms"] = g_host.last_backend_error_ms_;
    obj["host_power"] = hostPowerState();
    if (vbusKnown()) {
      obj["vbus_present"] = vbusPresent();
    } else {
      obj["vbus_present"] = nullptr;
    }
    char hex[32] = "";
    lastReportHexPreview(hex, sizeof(hex));
    obj["last_report_hex"] = hex;
    obj["last_error"] = lastError();
    usbHostAppendDiagnosisFields(obj, true, g_host.host_begin_ok, host_enabled_, isDeviceConnected(),
                                 g_host.usb_connect_event_count_, g_host.hid_interface_found_count_,
                                 g_host.hid_report_callback_count_, lastError());
  }

  void resetHostStats() override { g_host.resetStats(); }

 private:
  bool host_enabled_ = false;
  char manufacturer_[32] = "";
  char product_[32] = "";
  char status_[64] = "usb_host_not_enabled";
  char last_error_[96] = "";
};

UsbHidBackendEspUsbHost g_backend;
}  // namespace

UsbHidBackend& usbHidBackendInstance() { return g_backend; }

#endif  // ESPUSBHOST backend
