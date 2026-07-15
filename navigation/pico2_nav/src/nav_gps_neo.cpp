#include "nav_gps_neo.h"

#include "nav_app.h"
#include "nav_config.h"

#include <string.h>

bool NavGpsNeo::begin() {
#if NAV_GPS_ENABLED
  status_ = GpsStatus{};
  status_.enabled = true;
  status_.uart_num = NAV_GPS_UART_NUM;
  status_.tx_pin = NAV_GPS_UART_TX_PIN;
  status_.rx_pin = NAV_GPS_UART_RX_PIN;
  status_.baud = NAV_GPS_UART_BAUD;

  Serial1.setRX(status_.rx_pin);
  Serial1.setTX(status_.tx_pin);
  Serial1.begin(status_.baud);
  status_.configured = true;
  status_.last_update_ms = millis();
  return true;
#else
  status_.enabled = false;
  strlcpy(status_.last_error, "gps_disabled", sizeof(status_.last_error));
  return false;
#endif
}

bool NavGpsNeo::recentBytes(unsigned long now_ms) const {
  return status_.last_byte_ms > 0 && (now_ms - status_.last_byte_ms) <= kGpsNoBytesTimeoutMs;
}

uint8_t NavGpsNeo::deriveFixType() {
#if !NAV_GPS_ENABLED
  return 0;
#else
  if (parser_.location.isValid()) {
    if (parser_.altitude.isValid()) return 3;
    return 2;
  }
  if (parser_.satellites.isValid() && parser_.satellites.value() > 0) return 1;
  return 0;
#endif
}

void NavGpsNeo::updateDerivedStatus(unsigned long now_ms) {
#if NAV_GPS_ENABLED
  if (status_.last_byte_ms > 0 && (now_ms - status_.last_byte_ms) > kGpsNoBytesTimeoutMs) {
    status_.gps_ok = false;
    strlcpy(status_.last_error, "no_gps_bytes", sizeof(status_.last_error));
  } else if (status_.rx_bytes > 0) {
    status_.gps_ok = true;
    if (strcmp(status_.last_error, "no_gps_bytes") == 0) status_.last_error[0] = '\0';
  }

  status_.fix_type = deriveFixType();
  status_.has_fix = status_.fix_type >= 2;
  status_.valid_location = parser_.location.isValid();
  status_.valid_time = parser_.time.isValid();
  status_.valid_date = parser_.date.isValid();
  status_.sats =
      parser_.satellites.isValid() ? static_cast<uint8_t>(parser_.satellites.value()) : 0;
  status_.hdop = parser_.hdop.isValid() ? static_cast<float>(parser_.hdop.hdop()) : 0.0f;
  status_.lat = parser_.location.isValid() ? parser_.location.lat() : 0.0;
  status_.lon = parser_.location.isValid() ? parser_.location.lng() : 0.0;
  status_.altitude_m = parser_.altitude.isValid() ? static_cast<float>(parser_.altitude.meters()) : 0.0f;
  status_.speed_kmph = parser_.speed.isValid() ? static_cast<float>(parser_.speed.kmph()) : 0.0f;
  status_.course_deg = parser_.course.isValid() ? static_cast<float>(parser_.course.deg()) : 0.0f;
  status_.age_ms =
      status_.last_update_ms > 0 ? now_ms - status_.last_update_ms : 0;

  if (status_.has_fix && !had_fix_) {
    fix_acquire_ms_ = now_ms;
  }
  had_fix_ = status_.has_fix;
#endif
}

void NavGpsNeo::finalizeSentence(NavApp* app) {
#if NAV_GPS_ENABLED
  ++status_.sentence_count;
  if (sentence_had_valid_) {
    ++status_.valid_sentence_count;
  } else {
    ++status_.failed_checksum_count;
  }
  sentence_had_valid_ = false;

  if (raw_echo_ && app && line_len_ > 0) {
    line_buf_[line_len_] = '\0';
    app->emitGpsRaw(line_buf_);
  }
#endif
  line_len_ = 0;
}

void NavGpsNeo::poll(NavApp* app) {
#if !NAV_GPS_ENABLED
  (void)app;
  return;
#else
  if (!status_.configured) return;

  const unsigned long now_ms = millis();
  while (Serial1.available() > 0) {
    const char c = static_cast<char>(Serial1.read());
    ++status_.rx_bytes;
    status_.last_byte_ms = now_ms;
    status_.last_update_ms = now_ms;

    if (parser_.encode(c)) {
      sentence_had_valid_ = true;
    }

    if (c == '\n' || c == '\r') {
      if (line_len_ > 0) {
        finalizeSentence(app);
      }
      continue;
    }

    if (line_len_ + 1 < kLineCap) {
      line_buf_[line_len_++] = c;
    }
  }

  updateDerivedStatus(now_ms);
#endif
}

void NavGpsNeo::resetStats() {
  const GpsStatus keep = status_;
  status_ = GpsStatus{};
  status_.enabled = keep.enabled;
  status_.configured = keep.configured;
  status_.uart_num = keep.uart_num;
  status_.tx_pin = keep.tx_pin;
  status_.rx_pin = keep.rx_pin;
  status_.baud = keep.baud;
  line_len_ = 0;
  sentence_had_valid_ = false;
  had_fix_ = false;
  fix_acquire_ms_ = 0;
  parser_ = TinyGPSPlus{};
}

void NavGpsNeo::fillSensorSnapshot(NavSensorSnapshot& snap) const {
  snap.gps_fix = status_.fix_type;
  snap.sats = status_.sats;
  if (status_.valid_location) {
    snap.lat = status_.lat;
    snap.lon = status_.lon;
  } else {
    snap.lat = 0.0;
    snap.lon = 0.0;
  }
}

NavStatusFlags NavGpsNeo::statusFlags() const {
  NavStatusFlags flags;
  flags.sensors_ok = status_.gps_ok || NAV_FAKE_SENSORS;
  flags.gps_ok = status_.gps_ok;
  flags.gps_has_fix = status_.has_fix;
  flags.gps_sats = status_.sats;
  flags.gps_rx_bytes = status_.rx_bytes;
  flags.lidar_ok = false;
  flags.ultrasonic_ok = true;
  flags.baro_ok = true;
  flags.fake_sensors = NAV_FAKE_SENSORS;
  return flags;
}
