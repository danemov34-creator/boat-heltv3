#include "argo_joystick_store.h"

#include <Arduino.h>
#include <LittleFS.h>

namespace {

bool hasForbiddenTopLevel(const JsonDocument& body, const char*& field) {
  static const char* kForbidden[] = {
      "command", "throttle", "steering", "motor", "servo", "arm", "disarm",
      "manual_control", "rc_override", "set_servo", "raw_send", "bind_req"};
  for (const char* key : kForbidden) {
    if (!body[key].isNull()) {
      field = key;
      return true;
    }
  }
  return false;
}

}  // namespace

void ArgoJoystickStore::fillDefault(JsonDocument& doc) const {
  doc.clear();
  doc["schema_version"] = 1;
  doc["mode"] = kMode;
  doc["control_enabled"] = false;
  doc["safety_lock"] = kSafetyLock;
  doc["controller_type"] = "xbox";
  doc["source"] = "heltec_default_mapping";
  JsonObject m = doc["mapping"].to<JsonObject>();
  m["throttle"] = "right_trigger";
  m["steering"] = "left_stick_x";
  m["arm"] = "start+a";
  m["disarm"] = "back+b";
  m["deadman"] = "lb";
  m["throttle_deadzone"] = 0.08;
  m["steering_deadzone"] = 0.08;
  m["throttle_inverted"] = false;
  m["steering_inverted"] = false;
}

void ArgoJoystickStore::begin() {
  String raw;
  if (loadFromFs(raw)) {
    ram_json_ = raw;
    ram_only_ = false;
  } else {
    JsonDocument doc;
    fillDefault(doc);
    serializeJson(doc, ram_json_);
    if (saveToFs(ram_json_)) {
      ram_only_ = false;
    } else {
      ram_only_ = true;
    }
  }
}

bool ArgoJoystickStore::loadFromFs(String& out) const {
  if (!LittleFS.exists(kFilePath)) return false;
  File f = LittleFS.open(kFilePath, "r");
  if (!f) return false;
  out = f.readString();
  f.close();
  return out.length() > 0;
}

bool ArgoJoystickStore::saveToFs(const String& json) {
  File f = LittleFS.open(kFilePath, "w");
  if (!f) return false;
  const size_t n = f.print(json);
  f.close();
  return n == json.length();
}

void ArgoJoystickStore::getMapping(JsonDocument& doc) const {
  doc.clear();
  if (ram_json_.length() == 0 || deserializeJson(doc, ram_json_)) {
    fillDefault(doc);
  }
  doc["control_enabled"] = false;
  doc["mode"] = kMode;
  doc["safety_lock"] = kSafetyLock;
  doc["storage"] = ram_only_ ? "ram" : "littlefs";
}

void ArgoJoystickStore::getStatus(JsonDocument& doc) const {
  JsonDocument mapping;
  getMapping(mapping);
  doc.clear();
  doc["schema_version"] = 1;
  doc["mode"] = kMode;
  doc["control_enabled"] = false;
  doc["safety_lock"] = kSafetyLock;
  doc["mapping_loaded"] = true;
  doc["storage"] = ram_only_ ? "ram" : "littlefs";
  doc["controller_type"] = mapping["controller_type"] | "xbox";
  doc["blocked_count"] = blocked_count_;
  doc["joystick_input"] = "browser_gamepad_api";
  doc["device_reads_joystick"] = false;
  doc["reason"] = "Preview only. No command is sent to vehicle.";
}

void ArgoJoystickStore::logBlocked(const char* reason) const {
  blocked_count_++;
  Serial.printf("[argo_joy] JoystickControlBlockedM18: %s\n", reason ? reason : "?");
}

bool ArgoJoystickStore::validateAndNormalize(JsonDocument& body, String& err,
                                            const char*& event) const {
  event = "JoystickControlBlockedM18";
  const char* field = nullptr;
  if (hasForbiddenTopLevel(body, field)) {
    err = String("forbidden_field:") + field;
    return false;
  }
  if (body["control_enabled"].is<bool>() && body["control_enabled"].as<bool>()) {
    err = "control_enabled_true_rejected";
    return false;
  }
  if (body["mode"].is<const char*>() || body["mode"].is<String>()) {
    const char* mode = body["mode"];
    if (mode && String(mode) != kMode) {
      err = "mode_must_be_preview_only";
      return false;
    }
  }
  if (body["safety_lock"].is<const char*>() || body["safety_lock"].is<String>()) {
    const char* lock = body["safety_lock"];
    if (lock && String(lock) != kSafetyLock) {
      err = "safety_lock_must_be_CONTROL_DISABLED_M18";
      return false;
    }
  }
  if (!body["mapping"].is<JsonObject>()) {
    err = "mapping_required";
    event = "JoystickMappingInvalid";
    return false;
  }
  JsonObject m = body["mapping"].as<JsonObject>();
  if (!m["throttle"].is<const char*>() && !m["throttle"].is<String>()) {
    err = "mapping.throttle_required";
    event = "JoystickMappingInvalid";
    return false;
  }
  if (!m["steering"].is<const char*>() && !m["steering"].is<String>()) {
    err = "mapping.steering_required";
    event = "JoystickMappingInvalid";
    return false;
  }
  body["schema_version"] = 1;
  body["mode"] = kMode;
  body["control_enabled"] = false;
  body["safety_lock"] = kSafetyLock;
  if (!body["controller_type"].is<const char*>() && !body["controller_type"].is<String>()) {
    body["controller_type"] = "xbox";
  }
  event = nullptr;
  return true;
}

int ArgoJoystickStore::putMapping(JsonDocument& body, JsonDocument& out) {
  String err;
  const char* event = nullptr;
  if (!validateAndNormalize(body, err, event)) {
    logBlocked(err.c_str());
    out.clear();
    out["ok"] = false;
    out["event"] = event ? event : "JoystickControlBlockedM18";
    out["reason"] = err;
    out["control_enabled"] = false;
    out["safety_lock"] = kSafetyLock;
    out["mode"] = kMode;
    return 403;
  }
  String json;
  serializeJson(body, json);
  ram_json_ = json;
  if (saveToFs(json)) {
    ram_only_ = false;
  } else {
    ram_only_ = true;
  }
  out.clear();
  deserializeJson(out, json);
  out["ok"] = true;
  out["control_enabled"] = false;
  out["mode"] = kMode;
  out["safety_lock"] = kSafetyLock;
  out["storage"] = ram_only_ ? "ram" : "littlefs";
  out["message"] = "mapping saved preview_only";
  return 200;
}
