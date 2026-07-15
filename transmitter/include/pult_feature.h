#pragma once

#include <ArduinoJson.h>

#include "hardware_config.h"

inline bool pultFeatureFrozen() {
  return !kPultRuntimeEnabled || !kPultFeatureVisible;
}

inline void appendPultFrozenJson(JsonObject obj) {
  obj["enabled"] = false;
  obj["status"] = "development";
  obj["pult_status"] = "development";
  obj["control_allowed"] = false;
  obj["reason"] = "pult_feature_frozen";
}

inline void appendPultFrozenDoc(JsonDocument& doc) {
  appendPultFrozenJson(doc.to<JsonObject>());
}
