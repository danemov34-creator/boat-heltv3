#pragma once

#include "sensor_types.h"

#include <ArduinoJson.h>

class SensorApp;

class SensorSerial {
 public:
  bool begin(unsigned long wait_ms);
  bool beginCmdUart();
  bool ensureCmdUart();
  bool sendJsonToCmd(const JsonDocument& doc, SensorStats& stats);
  bool sendJsonToUsb(const JsonDocument& doc, SensorStats& stats);
  void pollCommands(SensorApp& app);

 private:
  void processLine(char* line, SensorApp& app);
  bool cmd_uart_ready_ = false;
};
