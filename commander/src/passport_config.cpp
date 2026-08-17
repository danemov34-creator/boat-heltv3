#include "passport_config.h"

#include <cstring>

namespace {
// ESP32 NVS namespace max length is 15 characters.
constexpr const char* kPassportCfgNs = "cmd_passcfg";

uint32_t fnv1a(const uint8_t* data, const size_t len) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < len; ++i) {
    hash ^= data[i];
    hash *= 16777619u;
  }
  return hash;
}

bool validPlatform(const char* p) {
  if (!p || !p[0]) return false;
  return strcasecmp(p, "boat") == 0 || strcasecmp(p, "rover") == 0 || strcasecmp(p, "fpv") == 0 ||
         strcasecmp(p, "airplane") == 0 || strcasecmp(p, "plane") == 0 ||
         strcasecmp(p, "unknown") == 0;
}
}  // namespace

void passportConfigApplyDefaults(CmdPassportConfig& out, const char* warning) {
  out = CmdPassportConfig{};
  strlcpy(out.platform_type, "unknown", sizeof(out.platform_type));
  if (warning && warning[0]) strlcpy(out.warning, warning, sizeof(out.warning));
}

void passportConfigToJson(const CmdPassportConfig& cfg, JsonObject out) {
  out["schema_version"] = cfg.schema_version;
  out["platform_type"] = cfg.platform_type;
  out["motor_count"] = cfg.motor_count;
  out["controller_name"] = cfg.controller_name;
  out["motor_type"] = cfg.motor_type;
  out["motor_model"] = cfg.motor_model;
  out["motor_power"] = cfg.motor_power;
  out["esc_type"] = cfg.esc_type;
  out["esc_model"] = cfg.esc_model;
  out["notes"] = cfg.notes;
  if (cfg.warning[0]) out["warning"] = cfg.warning;
  out["updated_at_ms"] = cfg.updated_at_ms;
}

bool passportConfigFromJson(JsonObjectConst in, CmdPassportConfig& out) {
  if (in.isNull()) return false;
  CmdPassportConfig tmp{};
  const char* plat = in["platform_type"] | "unknown";
  if (!validPlatform(plat)) plat = "unknown";
  strlcpy(tmp.platform_type, plat, sizeof(tmp.platform_type));
  if (strcasecmp(tmp.platform_type, "plane") == 0) {
    strlcpy(tmp.platform_type, "airplane", sizeof(tmp.platform_type));
  }
  int mc = in["motor_count"] | 0;
  if (mc < -1) mc = -1;
  if (mc > 16) mc = 16;
  tmp.motor_count = static_cast<int8_t>(mc);
  strlcpy(tmp.controller_name, in["controller_name"] | "", sizeof(tmp.controller_name));
  strlcpy(tmp.motor_type, in["motor_type"] | "", sizeof(tmp.motor_type));
  strlcpy(tmp.motor_model, in["motor_model"] | "", sizeof(tmp.motor_model));
  strlcpy(tmp.motor_power, in["motor_power"] | "", sizeof(tmp.motor_power));
  strlcpy(tmp.esc_type, in["esc_type"] | "", sizeof(tmp.esc_type));
  strlcpy(tmp.esc_model, in["esc_model"] | "", sizeof(tmp.esc_model));
  strlcpy(tmp.notes, in["notes"] | "", sizeof(tmp.notes));
  tmp.updated_at_ms = millis();
  tmp.version = CmdPassportConfig::kVersion;
  tmp.schema_version = CmdPassportConfig::kSchemaVersion;
  out = tmp;
  return true;
}

uint32_t CmdPassportConfigStorage::computeCrc(const CmdPassportConfig& rec) const {
  CmdPassportConfig tmp{};
  // Zero-fill so padding bytes do not break CRC across compiles.
  memcpy(&tmp, &rec, sizeof(tmp));
  tmp.crc = 0;
  return fnv1a(reinterpret_cast<const uint8_t*>(&tmp), sizeof(tmp));
}

bool CmdPassportConfigStorage::isValid(const CmdPassportConfig& rec) const {
  if (rec.version != CmdPassportConfig::kVersion) return false;
  if (!validPlatform(rec.platform_type)) return false;
  if (rec.crc != computeCrc(rec)) return false;
  return true;
}

bool CmdPassportConfigStorage::load(CmdPassportConfig& out) {
  if (!prefs_.begin(kPassportCfgNs, true)) {
    passportConfigApplyDefaults(out, "passport_config_nvs_open_failed");
    return false;
  }
  const size_t n = prefs_.getBytesLength("rec");
  CmdPassportConfig loaded{};
  bool ok = false;
  if (n == sizeof(CmdPassportConfig)) {
    prefs_.getBytes("rec", &loaded, sizeof(loaded));
    ok = isValid(loaded);
  }
  prefs_.end();
  if (!ok) {
    passportConfigApplyDefaults(out, "passport_config_corrupt_defaults");
    return false;
  }
  out = loaded;
  out.warning[0] = '\0';
  return true;
}

bool CmdPassportConfigStorage::save(const CmdPassportConfig& rec) {
  CmdPassportConfig copy{};
  memcpy(&copy, &rec, sizeof(copy));
  copy.version = CmdPassportConfig::kVersion;
  copy.schema_version = CmdPassportConfig::kSchemaVersion;
  copy.warning[0] = '\0';
  copy.crc = computeCrc(copy);
  if (!prefs_.begin(kPassportCfgNs, false)) {
    return false;
  }
  size_t written = prefs_.putBytes("rec", &copy, sizeof(copy));
  if (written != sizeof(copy)) {
    // Namespace may be full / fragmented — clear and retry once.
    prefs_.clear();
    written = prefs_.putBytes("rec", &copy, sizeof(copy));
  }
  prefs_.end();
  return written == sizeof(copy);
}

void CmdPassportConfigStorage::clear() {
  prefs_.begin(kPassportCfgNs, false);
  prefs_.clear();
  prefs_.end();
}
