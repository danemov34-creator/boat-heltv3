#pragma once

#include <ArduinoJson.h>

struct GpsUartStatus {
  bool enabled = false;
  bool configured = false;
  int uart_num = 0;
  int tx_pin = -1;
  int rx_pin = -1;
  uint32_t baud = 9600;
  uint32_t rx_bytes = 0;
  uint32_t sentence_count = 0;
  uint32_t valid_sentence_count = 0;
  uint32_t failed_checksum_count = 0;
  bool gps_ok = false;
  bool has_fix = false;
  bool valid_location = false;
  uint8_t fix_type = 0;
  uint8_t sats = 0;
  float hdop = 0.0f;
  double lat = 0.0;
  double lon = 0.0;
  float altitude_m = 0.0f;
  float speed_mps = 0.0f;
  float course_deg = 0.0f;
  unsigned long age_ms = 0;
  unsigned long last_byte_ms = 0;
  unsigned long last_update_ms = 0;
};

class EventLog;

class GpsUartLink {
 public:
  bool begin(EventLog* log);
  void update(unsigned long now_ms);

  const GpsUartStatus& status() const { return status_; }

 private:
  void updateDerivedStatus(unsigned long now_ms);
  uint8_t deriveFixType();

  EventLog* log_ = nullptr;
  HardwareSerial* serial_ = nullptr;
  GpsUartStatus status_{};
  bool uart_ready_ = false;

  static constexpr size_t kLineCap = 96;
  char line_buf_[kLineCap];
  size_t line_len_ = 0;
  bool sentence_had_valid_ = false;
};

const char* gpsUartStatusToString(const char* code);
const char* gpsSensorSummaryFromStatus(const GpsUartStatus& status);
void fillGpsPassportJson(JsonObject gps, const GpsUartStatus& status);
void fillGpsVehicleStatusJson(JsonObject gps, const GpsUartStatus& status);
void fillGpsCompactJson(JsonObject gu, const GpsUartStatus& status, bool include_coords);
