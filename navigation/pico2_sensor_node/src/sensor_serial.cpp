#include "sensor_serial.h"

#include "sensor_app.h"
#include "sensor_config.h"

#include <ArduinoJson.h>
#include <string.h>

namespace {

void trimLine(char* line) {
  if (!line) return;
  size_t len = strlen(line);
  while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) {
    line[--len] = '\0';
  }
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

bool SensorSerial::begin(const unsigned long wait_ms) {
  Serial.begin(115200);
  const unsigned long deadline = millis() + wait_ms;
  while (!Serial && millis() < deadline) {
    delay(10);
  }
  return true;
}

bool SensorSerial::beginCmdUart() {
  return ensureCmdUart();
}

bool SensorSerial::ensureCmdUart() {
  if (cmd_uart_ready_) return true;
  Serial1.setTX(PICO2_CMD_UART_TX_PIN);
  Serial1.setRX(PICO2_CMD_UART_RX_PIN);
  Serial1.begin(PICO2_CMD_UART_BAUD);
  cmd_uart_ready_ = true;
  return true;
}

bool SensorSerial::sendJsonToCmd(const JsonDocument& doc, SensorStats& stats) {
  if (!ensureCmdUart()) return false;
  serializeJson(doc, Serial1);
  Serial1.println();
  ++stats.tx_count;
  return true;
}

bool SensorSerial::sendJsonToUsb(const JsonDocument& doc, SensorStats& stats) {
  serializeJson(doc, Serial);
  Serial.println();
  ++stats.tx_count;
  return true;
}

void SensorSerial::pollCommands(SensorApp& app) {
  static char line_buf[96];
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
      continue;
    }
    line_buf[line_len++] = c;
  }
}

void SensorSerial::processLine(char* line, SensorApp& app) {
  strlcpy(app.stats().last_command, line, sizeof(app.stats().last_command));
  app.handleCommand(line);
}
