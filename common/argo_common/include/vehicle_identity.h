#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>

enum class VehicleIdentityState : uint8_t {
  kUnassigned = 0,
  kAssigned = 1,
  kConflict = 2,
  kLocked = 3,
};

struct CmdIdentityRecord {
  static constexpr uint8_t kVersion = 1;
  static constexpr uint8_t kSchemaVersion = 1;

  uint8_t version = kVersion;
  uint8_t passport_schema_version = kSchemaVersion;
  VehicleIdentityState identity_state = VehicleIdentityState::kUnassigned;
  char vehicle_id[33] = "";
  char node_id[33] = "";
  char display_name[64] = "";
  char vehicle_type[16] = "boat";
  char hardware_uid[40] = "";
  char assigned_by[24] = "";
  char assignment_mid[48] = "";
  uint32_t first_seen_ms = 0;
  uint32_t assigned_at_ms = 0;
  char last_error[48] = "";
  uint32_t crc = 0;
};

const char* vehicleIdentityStateToString(VehicleIdentityState state);
VehicleIdentityState vehicleIdentityStateFromString(const char* s);

void vehicleIdentityMakeHardwareUid(char* out, size_t out_len);
bool vehicleIdentityValidateVehicleId(const char* vehicle_id, String* reason_out = nullptr);
void vehicleIdentityVehicleIdToNodeId(const char* vehicle_id, char* node_out, size_t node_len);
bool vehicleIdentityProvisionPayloadSafe(JsonObjectConst p);

class CmdIdentityStorage {
 public:
  bool load(CmdIdentityRecord& out);
  bool save(const CmdIdentityRecord& rec);
  void clear();
  bool isValid(const CmdIdentityRecord& rec) const;

 private:
  Preferences prefs_;
  uint32_t computeCrc(const CmdIdentityRecord& rec) const;
};
