#pragma once

#include <ArduinoJson.h>

const char* usbHostDiagnosisFromState(bool compiled, bool host_begin_ok, bool host_enabled,
                                      bool connected, uint32_t usb_connect_events,
                                      uint32_t hid_interface_found, uint32_t hid_report_callbacks,
                                      const char* last_error);

void usbHostAppendDiagnosisFields(JsonObject obj, bool compiled, bool host_begin_ok,
                                  bool host_enabled, bool connected,
                                  uint32_t usb_connect_events, uint32_t hid_interface_found,
                                  uint32_t hid_report_callbacks, const char* last_error);
