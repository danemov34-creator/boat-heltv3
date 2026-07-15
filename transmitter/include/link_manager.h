#pragma once

#include <ArduinoJson.h>

#include <vector>

#include "link_driver.h"
#include "link_types.h"
#include "protocol_constants.h"

class LinkManager {
 public:
  ~LinkManager();
  void registerDriver(LinkDriver* driver);
  void begin();
  void update(unsigned long now_ms);

  LinkPolicyMode policyMode() const { return policy_mode_; }
  const char* activeLinkName() const;
  const char* primaryLinkName() const { return primary_link_.c_str(); }
  const char* backupLinkName() const { return backup_link_.c_str(); }

  bool setPolicy(LinkPolicyMode mode, const String& primary, const String& backup, String& err);
  bool setConfig(const String& link_name, const JsonObjectConst& cfg, JsonObject& applied,
                 String& err);
  bool resolveLinkForSend(const String& preferred_link, String& link_out, String& err) const;
  bool sendViaResolvedLink(const String& link_name, const String& line, const char* type_hint,
                           String& err);
  bool activeLinkSupportsRangeTest(String& err) const;

  int computeHealthScore(const LinkMetrics& m) const;
  void appendLinksSnapshot(JsonObject obj) const;
  void appendLinksSnapshot(JsonDocument& doc) const;
  void appendLinkHistoryJson(const String& link_name, JsonDocument& doc) const;
  void resetStats(const String& link_name);
  void noteLoraRx(const char* link_name, int rssi, float snr);
  void notePingRtt(const char* link_name, unsigned long rtt_ms);

  bool handleNsuCommand(const JsonDocument& msg, const JsonDocument& raw_msg, JsonDocument& response,
                        String& ack_mid);

  LinkDriver* findDriver(const char* name) const;

 private:
  std::vector<LinkDriver*> drivers_;
  LinkPolicyMode policy_mode_ = LinkPolicyMode::AUTO;
  String primary_link_ = "lora_heltec";
  String backup_link_ = "nrf24_stub";
  String active_link_ = "lora_heltec";
  mutable LinkMetrics scratch_;

  struct LinkHistRing {
    LinkHistoryEntry samples[kLinkHistorySize];
    size_t count = 0;
    size_t head = 0;
    void add(const LinkHistoryEntry& e);
    void toJson(JsonDocument& doc) const;
    void reset();
  };
  LinkHistRing history_[8];
  int history_index_for(const char* name) const;

  void refreshActiveLink();
  LinkDriver* bestAvailableDriver() const;
  void sampleHistory(LinkDriver* driver, unsigned long now_ms);
  void appendCapabilities(JsonObject obj, const LinkCapabilities& caps) const;
  void appendLinkMetrics(JsonObject obj, const LinkMetrics& m) const;
};
