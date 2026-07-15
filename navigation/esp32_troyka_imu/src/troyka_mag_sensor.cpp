#include "troyka_mag_sensor.h"

#include "sensor_config.h"

#include <Wire.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr uint8_t kAllowedWireAddrs[] = {0x1C, 0x1E};

void recoverI2cBus(const int sda_pin, const int scl_pin) {
  pinMode(sda_pin, INPUT_PULLUP);
  pinMode(scl_pin, INPUT_PULLUP);
  delay(1);
  if (digitalRead(sda_pin) == HIGH) return;

  pinMode(scl_pin, OUTPUT);
  pinMode(sda_pin, INPUT_PULLUP);
  for (int i = 0; i < 9; ++i) {
    digitalWrite(scl_pin, LOW);
    delayMicroseconds(5);
    digitalWrite(scl_pin, HIGH);
    delayMicroseconds(5);
  }
}

}  // namespace

float computeMagnitudeUt(const float x_uT, const float y_uT, const float z_uT) {
  return sqrtf(x_uT * x_uT + y_uT * y_uT + z_uT * z_uT);
}

void TroykaMagSensor::setStatus(const char* status, const bool ok) {
  strlcpy(status_.status, status, sizeof(status_.status));
  status_.ok = ok;
}

bool TroykaMagSensor::readRegister(const uint8_t wire_addr, const uint8_t reg, uint8_t& value) {
  Wire.beginTransmission(wire_addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(static_cast<int>(wire_addr), 1) != 1) return false;
  value = static_cast<uint8_t>(Wire.read());
  return true;
}

bool TroykaMagSensor::writeRegister(const uint8_t wire_addr, const uint8_t reg, const uint8_t value) {
  Wire.beginTransmission(wire_addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool TroykaMagSensor::probeAddress(const uint8_t wire_addr) {
  Wire.beginTransmission(wire_addr);
  if (Wire.endTransmission() != 0) return false;
  uint8_t who = 0;
  if (!readRegister(wire_addr, kWhoAmIReg, who)) return false;
  return who == kWhoAmIValue;
}

bool TroykaMagSensor::configureDefaults(const uint8_t wire_addr) {
  if (!writeRegister(wire_addr, kCtrlReg3, 0x00)) return false;
  if (!writeRegister(wire_addr, kCtrlReg2, 0x00)) return false;
  if (!writeRegister(wire_addr, kCtrlReg1, 0x70)) return false;
  delay(10);
  return true;
}

bool TroykaMagSensor::ensureBus() {
  if (bus_ready_) return true;
  return beginBus();
}

bool TroykaMagSensor::beginBus() {
  if (bus_ready_) return true;
  recoverI2cBus(ESP32_I2C_SDA_PIN, ESP32_I2C_SCL_PIN);
  Wire.begin(ESP32_I2C_SDA_PIN, ESP32_I2C_SCL_PIN);
  Wire.setClock(ESP32_I2C_FREQ_HZ);
  delay(10);
  bus_ready_ = true;
  return true;
}

size_t TroykaMagSensor::scanAllAddresses(uint8_t* out, const size_t max_out) {
  if (!ensureBus()) return 0;
  size_t count = 0;
  for (size_t i = 0; i < sizeof(kAllowedWireAddrs) && count < max_out; ++i) {
    const uint8_t addr = kAllowedWireAddrs[i];
    if (probeAddress(addr)) out[count++] = addr;
  }
  return count;
}

size_t TroykaMagSensor::rawI2cScan(uint8_t* out, const size_t max_out, uint8_t* sda_level,
                                   uint8_t* scl_level) {
  if (!ensureBus()) return 0;
  if (sda_level) *sda_level = static_cast<uint8_t>(digitalRead(ESP32_I2C_SDA_PIN));
  if (scl_level) *scl_level = static_cast<uint8_t>(digitalRead(ESP32_I2C_SCL_PIN));

  size_t count = 0;
  for (uint8_t addr = 0x03; addr <= 0x77 && count < max_out; ++addr) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) out[count++] = addr;
  }
  return count;
}

void TroykaMagSensor::finishDetectNotFound() {
  status_.present = false;
  status_.address = 0;
  status_.address_str[0] = '\0';
  configured_ = false;
  detect_complete_ = true;
  setStatus("not_detected", false);
}

bool TroykaMagSensor::startDetect() {
  status_ = MagnetometerStatus{};
  strlcpy(status_.bus, kEsp32I2cBusName, sizeof(status_.bus));
  status_.calibrated = false;
  strlcpy(status_.calibration_state, "uncalibrated", sizeof(status_.calibration_state));
  wire_addr_ = 0;
  configured_ = false;
  detect_complete_ = false;
  probe_index_ = 0;
  setStatus("scanning", false);
  return ensureBus();
}

bool TroykaMagSensor::stepDetect() {
  if (detect_complete_) return true;
  if (!bus_ready_ && !beginBus()) {
    finishDetectNotFound();
    return true;
  }
  if (probe_index_ >= sizeof(kAllowedWireAddrs)) {
    finishDetectNotFound();
    return true;
  }

  const uint8_t addr = kAllowedWireAddrs[probe_index_++];
  if (!probeAddress(addr)) return false;
  if (!configureDefaults(addr)) return false;

  wire_addr_ = addr;
  status_.present = true;
  status_.address = addr;
  snprintf(status_.address_str, sizeof(status_.address_str), "0x%02X", addr);
  configured_ = true;
  detect_complete_ = true;
  setStatus("ok", true);
  return true;
}

bool TroykaMagSensor::begin() {
  if (!startDetect()) return false;
  while (!stepDetect()) {
  }
  return status_.present;
}

float TroykaMagSensor::convertUt(const int16_t raw) const {
  return (static_cast<float>(raw) / kSens4Gauss) * 100.0f;
}

bool TroykaMagSensor::readMeasurement(const uint8_t wire_addr, int16_t& x, int16_t& y, int16_t& z) {
  const uint8_t reg = static_cast<uint8_t>(0x80 | kOutXL);
  Wire.beginTransmission(wire_addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(static_cast<int>(wire_addr), 6) != 6) return false;

  const uint8_t xl = static_cast<uint8_t>(Wire.read());
  const uint8_t xh = static_cast<uint8_t>(Wire.read());
  const uint8_t yl = static_cast<uint8_t>(Wire.read());
  const uint8_t yh = static_cast<uint8_t>(Wire.read());
  const uint8_t zl = static_cast<uint8_t>(Wire.read());
  const uint8_t zh = static_cast<uint8_t>(Wire.read());

  x = static_cast<int16_t>((xh << 8) | xl);
  y = static_cast<int16_t>((yh << 8) | yl);
  z = static_cast<int16_t>((zh << 8) | zl);
  return true;
}

void TroykaMagSensor::updateStatusFromRead(const unsigned long now_ms, const float x, const float y,
                                           const float z) {
  status_.x_uT = x;
  status_.y_uT = y;
  status_.z_uT = z;
  status_.magnitude_uT = computeMagnitudeUt(x, y, z);
  status_.temperature_c = 0.0f;
  status_.last_read_ms = now_ms;
  status_.age_ms = 0;
  status_.has_reading = true;
  status_.saturated =
      fabsf(x) > kMagSaturationUt || fabsf(y) > kMagSaturationUt || fabsf(z) > kMagSaturationUt;
  if (status_.saturated) {
    setStatus("saturated", false);
  } else {
    setStatus("ok", true);
  }
}

bool TroykaMagSensor::read(const unsigned long now_ms) {
  if (!configured_ || wire_addr_ == 0) return false;

  int16_t x = 0;
  int16_t y = 0;
  int16_t z = 0;
  if (!readMeasurement(wire_addr_, x, y, z)) {
    ++status_.read_errors;
    setStatus("read_error", false);
    if (status_.last_read_ms > 0) {
      status_.age_ms = now_ms - status_.last_read_ms;
    }
    return false;
  }

  ++status_.samples;
  updateStatusFromRead(now_ms, convertUt(x), convertUt(y), convertUt(z));
  return true;
}

unsigned long TroykaMagSensor::lastSampleAgeMs(const unsigned long now_ms) const {
  if (status_.last_read_ms == 0) return 0;
  return now_ms - status_.last_read_ms;
}

void TroykaMagSensor::refreshAge(const unsigned long now_ms) {
  if (status_.last_read_ms > 0) {
    status_.age_ms = now_ms - status_.last_read_ms;
    if (status_.present && status_.age_ms > kMagStaleTimeoutMs &&
        strcmp(status_.status, "not_detected") != 0) {
      setStatus("stale", false);
    }
  }
}

void TroykaMagSensor::resetStats() {
  status_.samples = 0;
  status_.read_errors = 0;
  status_.config_errors = 0;
}
