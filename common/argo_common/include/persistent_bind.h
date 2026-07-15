#pragma once

#include <Arduino.h>
#include <Preferences.h>

struct TxPersistentBindRecord {
  static constexpr uint8_t kVersion = 1;
  uint8_t version = kVersion;
  bool bound = false;
  char target_vehicle_id[32] = "";
  char target_node_id[32] = "";
  char bound_tx_id[32] = "";
  char bind_token[33] = "";
  char token_ref[9] = "";
  uint32_t bind_epoch = 0;
  uint32_t created_ms = 0;
  uint32_t updated_ms = 0;
  char last_error[48] = "";
  uint32_t crc = 0;
};

struct CmdPersistentBindRecord {
  static constexpr uint8_t kVersion = 1;
  uint8_t version = kVersion;
  bool bound = false;
  char own_vehicle_id[32] = "";
  char own_node_id[32] = "";
  char bound_tx_id[32] = "";
  char bind_token[33] = "";
  char token_ref[9] = "";
  uint32_t bind_epoch = 0;
  uint32_t bound_since_ms = 0;
  char last_error[48] = "";
  uint32_t crc = 0;
};

uint32_t persistentBindCrc32(const uint8_t* data, size_t len);
void persistentBindMakeToken(char* out, size_t out_len);
void persistentBindMakeTokenRef(const char* token, char* ref_out, size_t ref_len);
bool persistentBindTokenValid(const char* token);

class TxBindStorage {
 public:
  bool load(TxPersistentBindRecord& out);
  bool save(const TxPersistentBindRecord& rec);
  void clear();
  bool isValid(const TxPersistentBindRecord& rec) const;

 private:
  Preferences prefs_;
  uint32_t computeCrc(const TxPersistentBindRecord& rec) const;
};

class CmdBindStorage {
 public:
  bool load(CmdPersistentBindRecord& out);
  bool save(const CmdPersistentBindRecord& rec);
  void clear();
  bool isValid(const CmdPersistentBindRecord& rec) const;

 private:
  Preferences prefs_;
  uint32_t computeCrc(const CmdPersistentBindRecord& rec) const;
};
