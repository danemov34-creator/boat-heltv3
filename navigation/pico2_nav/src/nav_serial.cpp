#include "nav_serial.h"

#include "nav_app.h"
#include "nav_config.h"

#include <ArduinoJson.h>

namespace {

void trimLine(char* line) {
  if (!line) return;
  size_t len = strlen(line);
  while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) {
    line[--len] = '\0';
  }
  size_t start = 0;
  while (line[start] == ' ' || line[start] == '\t') ++start;
  if (start > 0) memmove(line, line + start, strlen(line + start) + 1);
}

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

}  // namespace

bool NavSerial::begin(unsigned long wait_ms) {
  Serial.begin(NAV_USB_SERIAL_BAUD);
  const unsigned long deadline = millis() + wait_ms;
  while (!Serial && millis() < deadline) {
    delay(10);
  }
  return true;
}

bool NavSerial::sendJson(const JsonDocument& doc, NavStats& stats) {
  serializeJson(doc, Serial);
  Serial.println();
  ++stats.tx_count;
  return true;
}

void NavSerial::pollCommands(NavApp& app) {
  static char line_buf[128];
  static size_t line_len = 0;

  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      if (line_len == 0) continue;
      line_buf[line_len] = '\0';
      trimLine(line_buf);
      if (line_buf[0]) {
        ++app.stats().rx_lines;
        processLine(line_buf, app);
      }
      line_len = 0;
      continue;
    }
    if (line_len + 1 >= sizeof(line_buf)) {
      line_len = 0;
      ++app.stats().parse_errors;
      strlcpy(app.stats().last_error, "line_too_long", sizeof(app.stats().last_error));
      app.stats().internal_error = true;
      continue;
    }
    line_buf[line_len++] = c;
  }
}

void NavSerial::processLine(char* line, NavApp& app) {
  if (line[0] == '{') {
    JsonDocument doc;
    if (deserializeJson(doc, line)) {
      ++app.stats().parse_errors;
      strlcpy(app.stats().last_error, "json_parse_error", sizeof(app.stats().last_error));
      return;
    }
    const char* cmd = doc["t"] | doc["cmd"] | "";
    if (cmd[0]) {
      app.handleCommand(cmd);
      return;
    }
  }
  app.handleCommand(line);
}
