#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>

/** Operator-configured vehicle passport (NVS). Local only — no cloud. */
struct CmdPassportConfig {
  static constexpr uint8_t kVersion = 1;
  static constexpr uint8_t kSchemaVersion = 2;

  uint8_t version = kVersion;
  uint8_t schema_version = kSchemaVersion;
  char platform_type[16] = "unknown";  // boat|rover|fpv|airplane|unknown
  int8_t motor_count = 0;              // 1..4 or -1 = custom
  char controller_name[48] = "";
  char motor_type[32] = "";
  char motor_model[48] = "";
  char motor_power[24] = "";
  char esc_type[32] = "";
  char esc_model[32] = "";
  char notes[96] = "";
  char warning[64] = "";  // corrupt→defaults warning
  uint32_t updated_at_ms = 0;
  uint32_t crc = 0;
};

class CmdPassportConfigStorage {
 public:
  bool load(CmdPassportConfig& out);
  bool save(const CmdPassportConfig& rec);
  void clear();
  bool isValid(const CmdPassportConfig& rec) const;

 private:
  Preferences prefs_;
  uint32_t computeCrc(const CmdPassportConfig& rec) const;
};

void passportConfigToJson(const CmdPassportConfig& cfg, JsonObject out);
bool passportConfigFromJson(JsonObjectConst in, CmdPassportConfig& out);
void passportConfigApplyDefaults(CmdPassportConfig& out, const char* warning);
