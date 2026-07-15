#pragma once

#include <ArduinoJson.h>
#include <WString.h>

// M18 preview-only joystick mapping persistence (no vehicle control).
class ArgoJoystickStore {
 public:
  static constexpr const char* kFilePath = "/argo_joystick_mapping.json";
  static constexpr const char* kSafetyLock = "CONTROL_DISABLED_M18";
  static constexpr const char* kMode = "preview_only";

  void begin();
  void fillDefault(JsonDocument& doc) const;
  void getMapping(JsonDocument& doc) const;
  // Returns HTTP status. On 200, out contains saved mapping. On 403, out has reject event.
  int putMapping(JsonDocument& body, JsonDocument& out);
  void getStatus(JsonDocument& doc) const;
  void logBlocked(const char* reason) const;

 private:
  mutable String ram_json_;
  bool ram_only_ = true;
  mutable uint32_t blocked_count_ = 0;

  bool loadFromFs(String& out) const;
  bool saveToFs(const String& json);
  bool validateAndNormalize(JsonDocument& body, String& err, const char*& event) const;
};
