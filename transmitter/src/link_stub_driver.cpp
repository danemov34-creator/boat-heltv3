#include "link_stub_driver.h"

LinkStubDriver::LinkStubDriver(const char* name, const char* transport, const char* note,
                               LinkCapabilities caps)
    : name_(name), transport_(transport), note_(note), caps_(caps) {
  enabled_ = false;
}

void LinkStubDriver::refreshMetrics(LinkMetrics& out) const {
  out.name = name_;
  out.transport = transport_;
  out.enabled = false;
  out.available = false;
  out.selected = false;
  out.role = "development";
  out.health_score = 0;
  out.warning = "development";
  out.status_note = note_;
}

bool LinkStubDriver::sendLine(const String& line, const char* type_hint, String& error_out) {
  (void)line;
  (void)type_hint;
  error_out = "selected_link_unavailable";
  return false;
}

bool LinkStubDriver::applyConfig(const JsonObjectConst& cfg, JsonObject& applied, String& error_out) {
  (void)cfg;
  (void)applied;
  error_out = "capability_not_supported";
  return false;
}
