#include "usb_host_event_log.h"

#include "event_log.h"

namespace {
EventLog* g_log = nullptr;
}  // namespace

void usbHostEventLogInit(EventLog* log) { g_log = log; }

void usbHostLogInfo(const char* message) {
  if (g_log && message) g_log->info("usb_host", message);
}

void usbHostLogWarn(const char* message) {
  if (g_log && message) g_log->warn("usb_host", message);
}
