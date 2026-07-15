#pragma once

#include "link_driver.h"

class LinkStubDriver : public LinkDriver {
 public:
  LinkStubDriver(const char* name, const char* transport, const char* note,
                 LinkCapabilities caps);

  const char* name() const override { return name_; }
  const char* transport() const override { return transport_; }
  bool isAvailable() const override { return false; }
  LinkCapabilities capabilities() const override { return caps_; }
  void refreshMetrics(LinkMetrics& out) const override;
  bool sendLine(const String& line, const char* type_hint, String& error_out) override;
  bool applyConfig(const JsonObjectConst& cfg, JsonObject& applied, String& error_out) override;
  void resetStats() override {}

 private:
  const char* name_;
  const char* transport_;
  const char* note_;
  LinkCapabilities caps_;
};
