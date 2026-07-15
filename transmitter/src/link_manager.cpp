#include "link_manager.h"

#include "protocol_constants.h"

#include <algorithm>
#include <cstring>

namespace {
constexpr int kMaxDrivers = 8;
constexpr unsigned long kHistorySampleMs = 1000;
unsigned long last_sample_ms = 0;

String nsuPayloadString(const JsonDocument& msg, const JsonDocument& raw, const char* key,
                        const String& def = "") {
  JsonVariantConst v = msg["p"][key];
  if (v.isNull()) v = raw["p"][key];
  if (v.isNull()) v = msg[key];
  if (v.isNull()) v = raw[key];
  if (v.isNull()) return def;
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    return s ? String(s) : def;
  }
  if (v.is<int>() || v.is<long>()) return String(v.as<int>());
  return def;
}

JsonObjectConst nsuPayloadObject(const JsonDocument& msg, const JsonDocument& raw) {
  JsonVariantConst v = msg["p"];
  if (v.isNull()) v = raw["p"];
  if (v.isNull()) return JsonObjectConst();
  return v.as<JsonObjectConst>();
}

JsonDocument nsuPayloadCopy(const JsonDocument& msg, const JsonDocument& raw) {
  JsonDocument out;
  JsonVariantConst v = msg["p"];
  if (v.isNull()) v = raw["p"];
  if (!v.isNull()) out.set(v);
  return out;
}
}  // namespace

LinkManager::~LinkManager() {}

void LinkManager::registerDriver(LinkDriver* driver) {
  if (!driver || drivers_.size() >= kMaxDrivers) return;
  drivers_.push_back(driver);
}

void LinkManager::begin() {
  for (LinkDriver* d : drivers_) {
    if (d) d->begin();
  }
  refreshActiveLink();
}

LinkDriver* LinkManager::findDriver(const char* name) const {
  if (!name || !name[0]) return nullptr;
  for (LinkDriver* d : drivers_) {
    if (d && strcmp(d->name(), name) == 0) return d;
  }
  return nullptr;
}

int LinkManager::history_index_for(const char* name) const {
  for (size_t i = 0; i < drivers_.size() && i < 8; ++i) {
    if (drivers_[i] && strcmp(drivers_[i]->name(), name) == 0) return static_cast<int>(i);
  }
  return -1;
}

void LinkManager::LinkHistRing::add(const LinkHistoryEntry& e) {
  samples[head] = e;
  head = (head + 1) % kLinkHistorySize;
  if (count < kLinkHistorySize) ++count;
}

void LinkManager::LinkHistRing::reset() {
  count = 0;
  head = 0;
}

void LinkManager::LinkHistRing::toJson(JsonDocument& doc) const {
  JsonArray arr = doc["samples"].to<JsonArray>();
  if (count == 0) return;
  const size_t start = (head + kLinkHistorySize - count) % kLinkHistorySize;
  for (size_t i = 0; i < count; ++i) {
    const LinkHistoryEntry& s = samples[(start + i) % kLinkHistorySize];
    JsonObject row = arr.add<JsonObject>();
    row["timestamp_ms"] = s.timestamp_ms;
    row["health_score"] = s.health_score;
    row["rssi"] = s.rssi;
    row["snr"] = s.snr;
    row["packet_loss_percent"] = s.packet_loss_percent;
    row["rtt_ms"] = s.rtt_ms;
    row["tx_count"] = s.tx_count;
    row["rx_count"] = s.rx_count;
    row["last_seen_age_ms"] = s.last_seen_age_ms;
  }
}

int LinkManager::computeHealthScore(const LinkMetrics& m) const {
  if (!m.available) return 0;
  int score = 100;
  if (m.last_seen_age_ms > 10000) return 0;
  if (m.last_seen_age_ms > 3000) score -= 30;
  if (m.packet_loss_percent > 30.0f) score -= 50;
  else if (m.packet_loss_percent > 10.0f) score -= 20;
  if (m.parse_errors > 0) score -= 10;
  if (m.rssi_last != 0 && m.rssi_last < -115) score -= 20;
  if (m.snr_last < 0.0f) score -= 20;
  if (score < 0) score = 0;
  if (score > 100) score = 100;
  return score;
}

LinkDriver* LinkManager::bestAvailableDriver() const {
  LinkDriver* best = nullptr;
  int best_score = -1;
  for (LinkDriver* d : drivers_) {
    if (!d || !d->isAvailable()) continue;
    LinkMetrics m;
    d->refreshMetrics(m);
    const int s = computeHealthScore(m);
    if (s > best_score) {
      best_score = s;
      best = d;
    }
  }
  return best;
}

void LinkManager::refreshActiveLink() {
  if (policy_mode_ == LinkPolicyMode::AUTO) {
    LinkDriver* best = bestAvailableDriver();
    active_link_ = best ? best->name() : "";
    return;
  }
  if (policy_mode_ == LinkPolicyMode::MANUAL) {
    LinkDriver* p = findDriver(primary_link_.c_str());
    active_link_ = (p && p->isAvailable()) ? primary_link_ : primary_link_;
    return;
  }
  active_link_ = primary_link_;
}

const char* LinkManager::activeLinkName() const {
  return active_link_.length() > 0 ? active_link_.c_str() : "";
}

bool LinkManager::setPolicy(const LinkPolicyMode mode, const String& primary, const String& backup,
                             String& err) {
  if (!linkPolicyModeImplemented(mode)) {
    err = "not_implemented";
    return false;
  }
  policy_mode_ = mode;
  if (primary.length() > 0) primary_link_ = primary;
  if (backup.length() > 0) backup_link_ = backup;
  refreshActiveLink();
  if (policy_mode_ == LinkPolicyMode::MANUAL) {
    LinkDriver* p = findDriver(primary_link_.c_str());
    if (!p || !p->isAvailable()) {
      err = "selected_link_unavailable";
      return false;
    }
  }
  err = "";
  return true;
}

bool LinkManager::resolveLinkForSend(const String& preferred_link, String& link_out,
                                      String& err) const {
  if (preferred_link.length() > 0) {
    LinkDriver* d = findDriver(preferred_link.c_str());
    if (!d) {
      err = "unknown_target";
      return false;
    }
    if (!d->isAvailable()) {
      err = "selected_link_unavailable";
      return false;
    }
    if (policy_mode_ == LinkPolicyMode::MANUAL && primary_link_ != preferred_link) {
      err = "manual_policy_link_mismatch";
      return false;
    }
    link_out = preferred_link;
    return true;
  }

  if (policy_mode_ == LinkPolicyMode::AUTO) {
    LinkDriver* best = bestAvailableDriver();
    if (!best) {
      err = "no_available_link";
      return false;
    }
    link_out = best->name();
    return true;
  }

  LinkDriver* p = findDriver(primary_link_.c_str());
  if (!p || !p->isAvailable()) {
    err = "selected_link_unavailable";
    return false;
  }
  link_out = primary_link_;
  return true;
}

bool LinkManager::sendViaResolvedLink(const String& link_name, const String& line,
                                       const char* type_hint, String& err) {
  LinkDriver* d = findDriver(link_name.c_str());
  if (!d || !d->isAvailable()) {
    err = "selected_link_unavailable";
    return false;
  }
  return d->sendLine(line, type_hint, err);
}

bool LinkManager::activeLinkSupportsRangeTest(String& err) const {
  const char* name = activeLinkName();
  LinkDriver* d = findDriver(name);
  if (!d || !d->isAvailable()) {
    err = "selected_link_unavailable";
    return false;
  }
  if (!d->supportsRangeTest()) {
    err = "capability_not_supported";
    return false;
  }
  return true;
}

bool LinkManager::setConfig(const String& link_name, const JsonObjectConst& cfg, JsonObject& applied,
                             String& err) {
  LinkDriver* d = findDriver(link_name.c_str());
  if (!d) {
    err = "unknown_target";
    return false;
  }
  return d->applyConfig(cfg, applied, err);
}

void LinkManager::appendCapabilities(JsonObject obj, const LinkCapabilities& caps) const {
  obj["rssi"] = caps.rssi;
  obj["snr"] = caps.snr;
  obj["packet_loss"] = caps.packet_loss;
  obj["rtt"] = caps.rtt;
  obj["tx_power_control"] = caps.tx_power_control;
  obj["frequency_control"] = caps.frequency_control;
  obj["channel_control"] = caps.channel_control;
  obj["air_rate_control"] = caps.air_rate_control;
  obj["broadcast"] = caps.broadcast;
  obj["unicast"] = caps.unicast;
  obj["ack"] = caps.ack;
  obj["range_test"] = caps.range_test;
}

void LinkManager::appendLinkMetrics(JsonObject obj, const LinkMetrics& m) const {
  LinkDriver* d = findDriver(m.name.c_str());
  obj["name"] = m.name;
  obj["enabled"] = m.enabled;
  obj["available"] = m.available;
  obj["selected"] = m.selected;
  obj["role"] = m.role;
  obj["transport"] = m.transport;
  obj["health_score"] = m.health_score;
  if (m.rssi_last != 0 || (d && d->capabilities().rssi)) obj["rssi_last"] = m.rssi_last;
  obj["rssi_min"] = m.rssi_min;
  obj["rssi_max"] = m.rssi_max;
  if (d && d->capabilities().snr) obj["snr_last"] = m.snr_last;
  obj["snr_min"] = m.snr_min;
  obj["snr_max"] = m.snr_max;
  obj["packet_loss_percent"] = m.packet_loss_percent;
  obj["rtt_last_ms"] = m.rtt_last_ms;
  obj["rtt_avg_ms"] = m.rtt_avg_ms;
  obj["last_seen_age_ms"] = m.last_seen_age_ms;
  obj["tx_count"] = m.tx_count;
  obj["rx_count"] = m.rx_count;
  obj["tx_bytes"] = m.tx_bytes;
  obj["rx_bytes"] = m.rx_bytes;
  obj["parse_errors"] = m.parse_errors;
  obj["oversized_drops"] = m.oversized_drops;
  obj["retry_count"] = m.retry_count;
  obj["error_count"] = m.error_count;
  obj["tx_power_dbm"] = m.tx_power_dbm;
  obj["frequency_hz"] = m.frequency_hz;
  obj["bandwidth_hz"] = m.bandwidth_hz;
  obj["spreading_factor"] = m.spreading_factor;
  obj["coding_rate"] = m.coding_rate;
  obj["sync_word"] = m.sync_word;
  obj["warning"] = m.warning;
  if (m.status_note.length() > 0) obj["status_note"] = m.status_note;
  JsonObject caps = obj["capabilities"].to<JsonObject>();
  if (d) appendCapabilities(caps, d->capabilities());
}

void LinkManager::appendLinksSnapshot(JsonObject doc) const {
  doc["policy_mode"] = linkPolicyModeToString(policy_mode_);
  doc["active_link"] = activeLinkName();
  doc["primary_link"] = primary_link_;
  doc["backup_link"] = backup_link_;
  JsonArray modes = doc["policy_modes"].to<JsonArray>();
  modes.add("AUTO");
  modes.add("MANUAL");
  modes.add("DUAL_SAFE");
  modes.add("FAILOVER");
  modes.add("BROADCAST_ALL_SAFE");
  JsonArray impl = doc["implemented_policy_modes"].to<JsonArray>();
  impl.add("AUTO");
  impl.add("MANUAL");
  JsonArray links = doc["links"].to<JsonArray>();
  for (LinkDriver* d : drivers_) {
    if (!d) continue;
    LinkMetrics m;
    d->refreshMetrics(m);
    m.health_score = computeHealthScore(m);
    m.selected = (active_link_ == d->name());
    if (m.selected) m.role = "primary";
    JsonObject row = links.add<JsonObject>();
    appendLinkMetrics(row, m);
  }
}

void LinkManager::appendLinksSnapshot(JsonDocument& doc) const {
  appendLinksSnapshot(doc.to<JsonObject>());
}

void LinkManager::appendLinkHistoryJson(const String& link_name, JsonDocument& doc) const {
  doc["link"] = link_name;
  const int idx = history_index_for(link_name.c_str());
  if (idx < 0) {
    doc["samples"].to<JsonArray>();
    return;
  }
  history_[idx].toJson(doc);
}

void LinkManager::resetStats(const String& link_name) {
  if (link_name.length() == 0) {
    for (LinkDriver* d : drivers_)
      if (d) d->resetStats();
    for (auto& h : history_) h.reset();
    return;
  }
  LinkDriver* d = findDriver(link_name.c_str());
  if (d) d->resetStats();
  const int idx = history_index_for(link_name.c_str());
  if (idx >= 0) history_[idx].reset();
}

void LinkManager::noteLoraRx(const char* link_name, const int rssi, const float snr) {
  LinkDriver* d = findDriver(link_name);
  if (d) d->noteRx(rssi, snr);
}

void LinkManager::notePingRtt(const char* link_name, const unsigned long rtt_ms) {
  LinkDriver* d = findDriver(link_name);
  if (d) d->notePingRtt(rtt_ms);
}

void LinkManager::sampleHistory(LinkDriver* driver, const unsigned long now_ms) {
  if (!driver) return;
  const int idx = history_index_for(driver->name());
  if (idx < 0) return;
  LinkMetrics m;
  driver->refreshMetrics(m);
  m.health_score = computeHealthScore(m);
  LinkHistoryEntry e;
  e.timestamp_ms = now_ms;
  e.health_score = m.health_score;
  e.rssi = m.rssi_last;
  e.snr = m.snr_last;
  e.packet_loss_percent = m.packet_loss_percent;
  e.rtt_ms = m.rtt_last_ms;
  e.tx_count = m.tx_count;
  e.rx_count = m.rx_count;
  e.last_seen_age_ms = m.last_seen_age_ms;
  history_[idx].add(e);
}

void LinkManager::update(const unsigned long now_ms) {
  for (LinkDriver* d : drivers_) {
    if (d) d->update();
  }
  refreshActiveLink();
  if (now_ms - last_sample_ms >= kHistorySampleMs) {
    last_sample_ms = now_ms;
    for (LinkDriver* d : drivers_) sampleHistory(d, now_ms);
  }
}

bool LinkManager::handleNsuCommand(const JsonDocument& msg, const JsonDocument& raw_msg,
                                    JsonDocument& response, String& ack_mid) {
  const char* type = msg["t"] | "";
  ack_mid = msg["mid"] | "";

  response.clear();
  response["v"] = 1;
  response["src"] = "tx";
  response["dst"] = "nsu";
  response["ts"] = millis();

  if (strcmp(type, "get_links") == 0) {
    response["t"] = "links_snapshot";
    response["ack"] = ack_mid;
    appendLinksSnapshot(response["p"].to<JsonObject>());
    return true;
  }

  if (strcmp(type, "set_link_policy") == 0) {
    const String mode_str = nsuPayloadString(msg, raw_msg, "mode", "AUTO");
    const String primary = nsuPayloadString(msg, raw_msg, "primary", primary_link_);
    const String backup = nsuPayloadString(msg, raw_msg, "backup", backup_link_);
    String err;
    response["t"] = "link_policy_ack";
    response["ack"] = ack_mid;
    if (!setPolicy(linkPolicyModeFromString(mode_str.c_str()), primary, backup, err)) {
      response["ok"] = false;
      response["reason"] = err;
      return true;
    }
    response["ok"] = true;
    JsonObject rp = response["p"].to<JsonObject>();
    rp["mode"] = linkPolicyModeToString(policy_mode_);
    rp["active_link"] = activeLinkName();
    return true;
  }

  if (strcmp(type, "set_link_config") == 0) {
    const String link = nsuPayloadString(msg, raw_msg, "link");
    JsonDocument cfg_doc = nsuPayloadCopy(msg, raw_msg);
    const JsonObjectConst cfg = cfg_doc.as<JsonObjectConst>();
    String err;
    response["t"] = "link_config_ack";
    response["ack"] = ack_mid;
    JsonObject rp = response["p"].to<JsonObject>();
    rp["link"] = link;
    JsonObject applied = rp["applied"].to<JsonObject>();
    if (!setConfig(link, cfg, applied, err)) {
      response["ok"] = false;
      response["reason"] = err;
      return true;
    }
    if (applied.size() == 0) {
      response["ok"] = false;
      response["reason"] = "no_config_fields";
      return true;
    }
    response["ok"] = true;
    return true;
  }

  if (strcmp(type, "get_link_history") == 0) {
    String link = nsuPayloadString(msg, raw_msg, "link");
    if (link.length() == 0) link = active_link_;
    response["t"] = "link_history";
    response["ack"] = ack_mid;
    JsonObject rp = response["p"].to<JsonObject>();
    rp["link"] = link;
    JsonDocument hist;
    appendLinkHistoryJson(link, hist);
    rp["samples"] = hist["samples"];
    return true;
  }

  return false;
}
