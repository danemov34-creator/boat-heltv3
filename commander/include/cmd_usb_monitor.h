#pragma once

#include <Arduino.h>

class App;

class CmdUsbMonitor {
 public:
  void poll(App& app);

 private:
  void processLine(char* line, App& app);
  char line_buf_[96];
  size_t line_len_ = 0;
};
