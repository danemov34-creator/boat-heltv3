#include "cmd_usb_monitor.h"

#include "app.h"

#include <string.h>

namespace {

bool strEqI(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    char ca = *a++;
    char cb = *b++;
    if (ca >= 'A' && ca <= 'Z') ca += 32;
    if (cb >= 'A' && cb <= 'Z') cb += 32;
    if (ca != cb) return false;
  }
  return *a == 0 && *b == 0;
}

void trimLine(char* line) {
  if (!line) return;
  size_t len = strlen(line);
  while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) {
    line[--len] = '\0';
  }
}

}  // namespace

void CmdUsbMonitor::poll(App& app) {
  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      if (line_len_ == 0) continue;
      line_buf_[line_len_] = '\0';
      trimLine(line_buf_);
      if (line_buf_[0]) processLine(line_buf_, app);
      line_len_ = 0;
      continue;
    }
    if (line_len_ + 1 >= sizeof(line_buf_)) {
      line_len_ = 0;
      continue;
    }
    line_buf_[line_len_++] = c;
  }
}

void CmdUsbMonitor::processLine(char* line, App& app) {
  if (strEqI(line, "pico_status")) {
    app.printPicoStatus();
    return;
  }
  if (strEqI(line, "sensor_status")) {
    app.printAggregateSensorStatus();
    return;
  }
}
