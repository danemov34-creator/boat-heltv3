// ARDU guarded param-set safety (M18) — safe_config whitelist only.
#pragma once

#include <Arduino.h>
#include <ctype.h>
#include <string.h>

namespace ardu_safety {

inline bool startsWithI(const char* s, const char* prefix) {
  if (!s || !prefix) return false;
  while (*prefix) {
    const char a = (*s >= 'a' && *s <= 'z') ? static_cast<char>(*s - 32) : *s;
    const char b = (*prefix >= 'a' && *prefix <= 'z') ? static_cast<char>(*prefix - 32) : *prefix;
    if (!*s || a != b) return false;
    ++s;
    ++prefix;
  }
  return true;
}

inline bool eqI(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    const char ca = (*a >= 'a' && *a <= 'z') ? static_cast<char>(*a - 32) : *a;
    const char cb = (*b >= 'a' && *b <= 'z') ? static_cast<char>(*b - 32) : *b;
    if (ca != cb) return false;
    ++a;
    ++b;
  }
  return *a == 0 && *b == 0;
}

enum class SafetyClass : uint8_t {
  SafeConfig = 0,
  FlightCritical,
  ActuatorOutput,
  ArmingControl,
  Unknown,
};

inline SafetyClass classifyParam(const char* id) {
  if (!id || !id[0]) return SafetyClass::Unknown;
  if (startsWithI(id, "ARMING") || startsWithI(id, "ARM_") || startsWithI(id, "DISARM") ||
      startsWithI(id, "PREARM") || startsWithI(id, "BRD_SAFETY") || startsWithI(id, "SAFETY") ||
      startsWithI(id, "MODE")) {
    return SafetyClass::ArmingControl;
  }
  if (startsWithI(id, "SERVO") || startsWithI(id, "RCMAP") || startsWithI(id, "RC") ||
      startsWithI(id, "MOT") || startsWithI(id, "MOTOR") || startsWithI(id, "PWM") ||
      startsWithI(id, "THR") || startsWithI(id, "THROTTLE") || startsWithI(id, "RUDDER") ||
      startsWithI(id, "ESC") || startsWithI(id, "OUTPUT")) {
    return SafetyClass::ActuatorOutput;
  }
  if (startsWithI(id, "EKF") || startsWithI(id, "AHRS") || startsWithI(id, "INS") ||
      startsWithI(id, "GPS") || startsWithI(id, "COMPASS") || startsWithI(id, "FENCE") ||
      startsWithI(id, "FS_") || startsWithI(id, "FAILSAFE") || startsWithI(id, "RTL") ||
      startsWithI(id, "LAND") || startsWithI(id, "NAV_") || startsWithI(id, "BATT")) {
    return SafetyClass::FlightCritical;
  }
  if (startsWithI(id, "FRAME") || startsWithI(id, "SERIAL") || startsWithI(id, "WP_") ||
      startsWithI(id, "CRUISE") || startsWithI(id, "SPEED") || startsWithI(id, "ARGO_TEST")) {
    return SafetyClass::SafeConfig;
  }
  return SafetyClass::Unknown;
}

inline bool isWhitelistedSafeConfig(const char* id) {
  static const char* kAllowed[] = {
      "ARGO_TEST_PARAM", "FRAME_CLASS", "FRAME_TYPE", "SERIAL1_PROTOCOL",
      "SERIAL2_PROTOCOL", "WP_RADIUS", "CRUISE_SPEED", nullptr};
  for (const char** p = kAllowed; *p; ++p) {
    if (eqI(id, *p)) return true;
  }
  return false;
}

inline const char* safetyClassName(SafetyClass c) {
  switch (c) {
    case SafetyClass::SafeConfig:
      return "safe_config";
    case SafetyClass::FlightCritical:
      return "flight_critical";
    case SafetyClass::ActuatorOutput:
      return "actuator_output";
    case SafetyClass::ArmingControl:
      return "arming_control";
    default:
      return "unknown";
  }
}

// Returns nullptr on allow; otherwise reject reason token.
inline const char* rejectGuardedParamSet(const char* id, const bool bench_mode,
                                         const bool operator_confirmed,
                                         const char* claimed_safety) {
  if (!bench_mode) return "bench_mode_required";
  if (!operator_confirmed) return "operator_confirmation_required";
  if (!id || !id[0]) return "param_required";
  const SafetyClass cls = classifyParam(id);
  if (cls != SafetyClass::SafeConfig) return "safety_class_blocked";
  if (claimed_safety && claimed_safety[0] && !eqI(claimed_safety, "safe_config")) {
    return "safety_class_blocked";
  }
  if (!isWhitelistedSafeConfig(id)) return "param_not_whitelisted";
  return nullptr;
}

}  // namespace ardu_safety
