#pragma once

#include "nav_types.h"

#include <ArduinoJson.h>

class NavSerial {
 public:
  bool begin(unsigned long wait_ms);
  bool sendJson(const JsonDocument& doc, NavStats& stats);
  void pollCommands(class NavApp& app);

 private:
  void processLine(char* line, class NavApp& app);
};
