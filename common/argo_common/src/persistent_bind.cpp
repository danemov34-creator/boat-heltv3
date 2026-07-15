#include "persistent_bind.h"

#include <esp_random.h>

namespace {
constexpr const char* kTxNs = "argo_tx_bind";
constexpr const char* kCmdNs = "argo_cmd_bind";

uint32_t fnv1a(const uint8_t* data, const size_t len) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < len; ++i) {
    hash ^= data[i];
    hash *= 16777619u;
  }
  return hash;
}

void writeTokenHex(char* out, const size_t out_len) {
  if (!out || out_len < 33) return;
  for (int i = 0; i < 16; ++i) {
    const uint8_t b = static_cast<uint8_t>(esp_random() & 0xFF);
    snprintf(out + i * 2, out_len - i * 2, "%02x", b);
  }
  out[32] = '\0';
}
}  // namespace

uint32_t persistentBindCrc32(const uint8_t* data, const size_t len) { return fnv1a(data, len); }

void persistentBindMakeToken(char* out, const size_t out_len) { writeTokenHex(out, out_len); }

void persistentBindMakeTokenRef(const char* token, char* ref_out, const size_t ref_len) {
  if (!ref_out || ref_len < 2) return;
  ref_out[0] = '\0';
  if (!token || !token[0]) return;
  const size_t n = strlen(token);
  const size_t take = n < 8 ? n : 8;
  memcpy(ref_out, token, take);
  ref_out[take] = '\0';
}

bool persistentBindTokenValid(const char* token) {
  if (!token || strlen(token) < 16) return false;
  for (const char* p = token; *p; ++p) {
    const char c = *p;
    const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!hex) return false;
  }
  return true;
}

uint32_t TxBindStorage::computeCrc(const TxPersistentBindRecord& rec) const {
  TxPersistentBindRecord tmp = rec;
  tmp.crc = 0;
  return fnv1a(reinterpret_cast<const uint8_t*>(&tmp), sizeof(tmp));
}

bool TxBindStorage::isValid(const TxPersistentBindRecord& rec) const {
  if (rec.version != TxPersistentBindRecord::kVersion) return false;
  if (!rec.bound) return true;
  if (!rec.target_vehicle_id[0] || !rec.bound_tx_id[0]) return false;
  if (!persistentBindTokenValid(rec.bind_token)) return false;
  return rec.crc == computeCrc(rec);
}

bool TxBindStorage::load(TxPersistentBindRecord& out) {
  out = TxPersistentBindRecord{};
  if (!prefs_.begin(kTxNs, true)) return false;
  out.version = prefs_.getUChar("ver", 0);
  out.bound = prefs_.getBool("bound", false);
  prefs_.getString("vid", out.target_vehicle_id, sizeof(out.target_vehicle_id));
  prefs_.getString("nid", out.target_node_id, sizeof(out.target_node_id));
  prefs_.getString("txid", out.bound_tx_id, sizeof(out.bound_tx_id));
  prefs_.getString("token", out.bind_token, sizeof(out.bind_token));
  prefs_.getString("tref", out.token_ref, sizeof(out.token_ref));
  out.bind_epoch = prefs_.getUInt("epoch", 0);
  out.created_ms = prefs_.getUInt("created", 0);
  out.updated_ms = prefs_.getUInt("updated", 0);
  prefs_.getString("err", out.last_error, sizeof(out.last_error));
  out.crc = prefs_.getUInt("crc", 0);
  prefs_.end();
  return isValid(out);
}

bool TxBindStorage::save(const TxPersistentBindRecord& rec) {
  TxPersistentBindRecord tmp = rec;
  tmp.crc = computeCrc(tmp);
  if (!prefs_.begin(kTxNs, false)) return false;
  prefs_.putUChar("ver", tmp.version);
  prefs_.putBool("bound", tmp.bound);
  prefs_.putString("vid", tmp.target_vehicle_id);
  prefs_.putString("nid", tmp.target_node_id);
  prefs_.putString("txid", tmp.bound_tx_id);
  prefs_.putString("token", tmp.bind_token);
  prefs_.putString("tref", tmp.token_ref);
  prefs_.putUInt("epoch", tmp.bind_epoch);
  prefs_.putUInt("created", tmp.created_ms);
  prefs_.putUInt("updated", tmp.updated_ms);
  prefs_.putString("err", tmp.last_error);
  prefs_.putUInt("crc", tmp.crc);
  prefs_.end();
  return true;
}

void TxBindStorage::clear() {
  if (!prefs_.begin(kTxNs, false)) return;
  prefs_.clear();
  prefs_.end();
}

uint32_t CmdBindStorage::computeCrc(const CmdPersistentBindRecord& rec) const {
  CmdPersistentBindRecord tmp = rec;
  tmp.crc = 0;
  return fnv1a(reinterpret_cast<const uint8_t*>(&tmp), sizeof(tmp));
}

bool CmdBindStorage::isValid(const CmdPersistentBindRecord& rec) const {
  if (rec.version != CmdPersistentBindRecord::kVersion) return false;
  if (!rec.bound) return true;
  if (!rec.own_vehicle_id[0] || !rec.bound_tx_id[0]) return false;
  if (!persistentBindTokenValid(rec.bind_token)) return false;
  return rec.crc == computeCrc(rec);
}

bool CmdBindStorage::load(CmdPersistentBindRecord& out) {
  out = CmdPersistentBindRecord{};
  if (!prefs_.begin(kCmdNs, true)) return false;
  out.version = prefs_.getUChar("ver", 0);
  out.bound = prefs_.getBool("bound", false);
  prefs_.getString("vid", out.own_vehicle_id, sizeof(out.own_vehicle_id));
  prefs_.getString("nid", out.own_node_id, sizeof(out.own_node_id));
  prefs_.getString("txid", out.bound_tx_id, sizeof(out.bound_tx_id));
  prefs_.getString("token", out.bind_token, sizeof(out.bind_token));
  prefs_.getString("tref", out.token_ref, sizeof(out.token_ref));
  out.bind_epoch = prefs_.getUInt("epoch", 0);
  out.bound_since_ms = prefs_.getUInt("since", 0);
  prefs_.getString("err", out.last_error, sizeof(out.last_error));
  out.crc = prefs_.getUInt("crc", 0);
  prefs_.end();
  return isValid(out);
}

bool CmdBindStorage::save(const CmdPersistentBindRecord& rec) {
  CmdPersistentBindRecord tmp = rec;
  tmp.crc = computeCrc(tmp);
  if (!prefs_.begin(kCmdNs, false)) return false;
  prefs_.putUChar("ver", tmp.version);
  prefs_.putBool("bound", tmp.bound);
  prefs_.putString("vid", tmp.own_vehicle_id);
  prefs_.putString("nid", tmp.own_node_id);
  prefs_.putString("txid", tmp.bound_tx_id);
  prefs_.putString("token", tmp.bind_token);
  prefs_.putString("tref", tmp.token_ref);
  prefs_.putUInt("epoch", tmp.bind_epoch);
  prefs_.putUInt("since", tmp.bound_since_ms);
  prefs_.putString("err", tmp.last_error);
  prefs_.putUInt("crc", tmp.crc);
  prefs_.end();
  return true;
}

void CmdBindStorage::clear() {
  if (!prefs_.begin(kCmdNs, false)) return;
  prefs_.clear();
  prefs_.end();
}
