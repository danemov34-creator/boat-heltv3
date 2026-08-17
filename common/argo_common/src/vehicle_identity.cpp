#include "vehicle_identity.h"

#include <cstring>

namespace {
// ESP32 NVS namespace max length is 15 characters.
constexpr const char* kIdentityNs = "cmd_identity";

const char* kAllowedPrefixes[] = {
    "BOAT", "ROVER", "DRONE", "FPV", "PLANE", "VEH", "GATEWAY", "PAYLOAD", nullptr};

uint32_t fnv1a(const uint8_t* data, const size_t len) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < len; ++i) {
    hash ^= data[i];
    hash *= 16777619u;
  }
  return hash;
}

bool isUpperAlphaNumDash(const char* s) {
  if (!s) return false;
  for (const char* p = s; *p; ++p) {
    const char c = *p;
    const bool ok =
        (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
    if (!ok) return false;
  }
  return true;
}

bool hasForbiddenControlKeys(JsonObjectConst p) {
  // Returns true when payload is SAFE (no forbidden actuator/control keys).
  static const char* kForbidden[] = {
      "thr",           "str",
      "throttle",      "steering",
      "arm",           "servo",
      "mode_cmd",      "manual_control",
      "mc",            "route",
      "mission",       "swarm",
      "mavlink_system_id", "sysid",
      nullptr};
  for (const char** key = kForbidden; *key; ++key) {
    if (!p[*key].isNull()) return false;
  }
  // Identity-only: rewrite_mavlink_sysid must not be true.
  if (p["rewrite_mavlink_sysid"] | false) return false;
  if (p["enable_control"] | false) return false;
  return true;
}
}  // namespace

const char* vehicleIdentityStateToString(const VehicleIdentityState state) {
  switch (state) {
    case VehicleIdentityState::kAssigned:
      return "ASSIGNED";
    case VehicleIdentityState::kConflict:
      return "CONFLICT";
    case VehicleIdentityState::kLocked:
      return "LOCKED";
    case VehicleIdentityState::kUnassigned:
    default:
      return "UNASSIGNED";
  }
}

VehicleIdentityState vehicleIdentityStateFromString(const char* s) {
  if (!s || !s[0]) return VehicleIdentityState::kUnassigned;
  if (strcasecmp(s, "ASSIGNED") == 0) return VehicleIdentityState::kAssigned;
  if (strcasecmp(s, "CONFLICT") == 0) return VehicleIdentityState::kConflict;
  if (strcasecmp(s, "LOCKED") == 0) return VehicleIdentityState::kLocked;
  return VehicleIdentityState::kUnassigned;
}

void vehicleIdentityMakeHardwareUid(char* out, const size_t out_len) {
  if (!out || out_len < 20) return;
  const uint64_t mac = ESP.getEfuseMac();
  snprintf(out, out_len, "esp32-%012llx", static_cast<unsigned long long>(mac));
}

bool vehicleIdentityValidateVehicleId(const char* vehicle_id, String* reason_out) {
  if (reason_out) *reason_out = "";
  if (!vehicle_id || !vehicle_id[0]) {
    if (reason_out) *reason_out = "vehicle_id_invalid";
    return false;
  }
  if (strlen(vehicle_id) > 32) {
    if (reason_out) *reason_out = "vehicle_id_invalid";
    return false;
  }
  if (!isUpperAlphaNumDash(vehicle_id)) {
    if (reason_out) *reason_out = "vehicle_id_invalid";
    return false;
  }

  int dash = -1;
  for (int i = 0; vehicle_id[i]; ++i) {
    if (vehicle_id[i] == '-') {
      dash = i;
      break;
    }
  }
  if (dash <= 0) {
    if (reason_out) *reason_out = "vehicle_id_invalid";
    return false;
  }

  char prefix[16] = "";
  strncpy(prefix, vehicle_id, static_cast<size_t>(dash));
  prefix[dash] = '\0';
  bool prefix_ok = false;
  for (const char** p = kAllowedPrefixes; *p; ++p) {
    if (strcmp(prefix, *p) == 0) {
      prefix_ok = true;
      break;
    }
  }
  if (!prefix_ok) {
    if (reason_out) *reason_out = "vehicle_id_invalid";
    return false;
  }

  const char* digits = vehicle_id + dash + 1;
  if (strlen(digits) != 3) {
    if (reason_out) *reason_out = "vehicle_id_invalid";
    return false;
  }
  for (int i = 0; i < 3; ++i) {
    if (digits[i] < '0' || digits[i] > '9') {
      if (reason_out) *reason_out = "vehicle_id_invalid";
      return false;
    }
  }
  return true;
}

void vehicleIdentityVehicleIdToNodeId(const char* vehicle_id, char* node_out,
                                        const size_t node_len) {
  if (!node_out || node_len == 0) return;
  node_out[0] = '\0';
  if (!vehicle_id || !vehicle_id[0]) return;
  size_t j = 0;
  for (size_t i = 0; vehicle_id[i] && j + 1 < node_len; ++i) {
    const char c = vehicle_id[i];
    node_out[j++] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c;
  }
  node_out[j] = '\0';
}

bool vehicleIdentityProvisionPayloadSafe(JsonObjectConst p) {
  if (p.isNull()) return true;
  return hasForbiddenControlKeys(p);
}

uint32_t CmdIdentityStorage::computeCrc(const CmdIdentityRecord& rec) const {
  CmdIdentityRecord tmp = rec;
  tmp.crc = 0;
  return fnv1a(reinterpret_cast<const uint8_t*>(&tmp), sizeof(tmp));
}

bool CmdIdentityStorage::isValid(const CmdIdentityRecord& rec) const {
  if (rec.version != CmdIdentityRecord::kVersion) return false;
  if (rec.hardware_uid[0] == '\0') return false;
  if (rec.crc != computeCrc(rec)) return false;
  if (rec.identity_state == VehicleIdentityState::kAssigned) {
    if (!vehicleIdentityValidateVehicleId(rec.vehicle_id, nullptr)) return false;
  }
  return true;
}

bool CmdIdentityStorage::load(CmdIdentityRecord& out) {
  out = CmdIdentityRecord{};
  if (!prefs_.begin(kIdentityNs, true)) return false;
  out.version = prefs_.getUChar("ver", 0);
  out.passport_schema_version =
      prefs_.getUChar("schema", CmdIdentityRecord::kSchemaVersion);
  out.identity_state =
      static_cast<VehicleIdentityState>(prefs_.getUChar("state", 0));
  prefs_.getString("vid", out.vehicle_id, sizeof(out.vehicle_id));
  prefs_.getString("nid", out.node_id, sizeof(out.node_id));
  prefs_.getString("dname", out.display_name, sizeof(out.display_name));
  prefs_.getString("vtype", out.vehicle_type, sizeof(out.vehicle_type));
  prefs_.getString("hwuid", out.hardware_uid, sizeof(out.hardware_uid));
  prefs_.getString("aby", out.assigned_by, sizeof(out.assigned_by));
  prefs_.getString("amid", out.assignment_mid, sizeof(out.assignment_mid));
  out.first_seen_ms = prefs_.getUInt("seen", 0);
  out.assigned_at_ms = prefs_.getUInt("assigned", 0);
  prefs_.getString("err", out.last_error, sizeof(out.last_error));
  out.crc = prefs_.getUInt("crc", 0);
  prefs_.end();
  return isValid(out);
}

bool CmdIdentityStorage::save(const CmdIdentityRecord& rec) {
  CmdIdentityRecord tmp = rec;
  tmp.crc = computeCrc(tmp);
  if (!prefs_.begin(kIdentityNs, false)) return false;
  prefs_.putUChar("ver", tmp.version);
  prefs_.putUChar("schema", tmp.passport_schema_version);
  prefs_.putUChar("state", static_cast<uint8_t>(tmp.identity_state));
  prefs_.putString("vid", tmp.vehicle_id);
  prefs_.putString("nid", tmp.node_id);
  prefs_.putString("dname", tmp.display_name);
  prefs_.putString("vtype", tmp.vehicle_type);
  prefs_.putString("hwuid", tmp.hardware_uid);
  prefs_.putString("aby", tmp.assigned_by);
  prefs_.putString("amid", tmp.assignment_mid);
  prefs_.putUInt("seen", tmp.first_seen_ms);
  prefs_.putUInt("assigned", tmp.assigned_at_ms);
  prefs_.putString("err", tmp.last_error);
  prefs_.putUInt("crc", tmp.crc);
  prefs_.end();
  return true;
}

void CmdIdentityStorage::clear() {
  if (!prefs_.begin(kIdentityNs, false)) return;
  prefs_.clear();
  prefs_.end();
}
