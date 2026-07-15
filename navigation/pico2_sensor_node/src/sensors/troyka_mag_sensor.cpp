#include "sensors/troyka_mag_sensor.h"

#include "sensor_config.h"

#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

i2c_inst_t* const kI2c = i2c0;
constexpr uint32_t kI2cProbeTimeoutUs = 2000;
constexpr uint32_t kI2cCmdTimeoutUs = 100000;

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
  const int written = i2c_write_timeout_us(kI2c, wire_addr, &reg, 1, true, kI2cCmdTimeoutUs);
  if (written != 1) return false;
  const int read = i2c_read_timeout_us(kI2c, wire_addr, &value, 1, false, kI2cCmdTimeoutUs);
  return read == 1;
}

bool TroykaMagSensor::writeRegister(const uint8_t wire_addr, const uint8_t reg, const uint8_t value) {
  const uint8_t tx[2] = {reg, value};
  const int written = i2c_write_timeout_us(kI2c, wire_addr, tx, sizeof(tx), false, kI2cCmdTimeoutUs);
  return written == static_cast<int>(sizeof(tx));
}

bool TroykaMagSensor::probeAddress(const uint8_t wire_addr) {
  uint8_t who = 0;
  if (!readRegister(wire_addr, kWhoAmIReg, who)) return false;
  return who == kWhoAmIValue;
}

bool TroykaMagSensor::configureDefaults(const uint8_t wire_addr) {
  if (!writeRegister(wire_addr, kCtrlReg3, 0x00)) return false;  // continuous mode
  if (!writeRegister(wire_addr, kCtrlReg2, 0x00)) return false;  // ±4 gauss
  if (!writeRegister(wire_addr, kCtrlReg1, 0x70)) return false;  // XYZ on, high perf
  delay(10);
  return true;
}

bool TroykaMagSensor::ensureBus() {
  if (bus_ready_) return true;
  return beginBus();
}

bool TroykaMagSensor::beginBus() {
#if !ENABLE_TROYKA_IMU_MAG
  return false;
#else
  if (bus_ready_) {
    i2c_deinit(kI2c);
    bus_ready_ = false;
  }
  recoverI2cBus(PICO2_I2C_SDA_PIN, PICO2_I2C_SCL_PIN);
  i2c_init(kI2c, PICO2_I2C_FREQ_HZ);
  gpio_set_function(PICO2_I2C_SDA_PIN, GPIO_FUNC_I2C);
  gpio_set_function(PICO2_I2C_SCL_PIN, GPIO_FUNC_I2C);
  gpio_pull_up(PICO2_I2C_SDA_PIN);
  gpio_pull_up(PICO2_I2C_SCL_PIN);
  bus_ready_ = true;
  return true;
#endif
}

size_t TroykaMagSensor::scanAllAddresses(uint8_t* out, const size_t max_out) {
#if !ENABLE_TROYKA_IMU_MAG
  (void)out;
  (void)max_out;
  return 0;
#else
  if (!ensureBus()) return 0;
  size_t count = 0;
  for (size_t i = 0; i < kAllowedWireAddrCount && count < max_out; ++i) {
    const uint8_t addr = kAllowedWireAddrs[i];
    if (probeAddress(addr)) out[count++] = addr;
  }
  return count;
#endif
}

size_t TroykaMagSensor::rawI2cScan(uint8_t* out, const size_t max_out, uint8_t* sda_level,
                                   uint8_t* scl_level) {
#if !ENABLE_TROYKA_IMU_MAG
  (void)out;
  (void)max_out;
  (void)sda_level;
  (void)scl_level;
  return 0;
#else
  if (!ensureBus()) return 0;
  if (sda_level) *sda_level = static_cast<uint8_t>(digitalRead(PICO2_I2C_SDA_PIN));
  if (scl_level) *scl_level = static_cast<uint8_t>(digitalRead(PICO2_I2C_SCL_PIN));

  size_t count = 0;
  uint8_t dummy = 0;
  for (uint8_t addr = 0x03; addr <= 0x77 && count < max_out; ++addr) {
    const int ret = i2c_write_timeout_us(kI2c, addr, &dummy, 1, false, kI2cProbeTimeoutUs);
    if (ret == 1) out[count++] = addr;
  }
  return count;
#endif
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
#if !ENABLE_TROYKA_IMU_MAG
  finishDetectNotFound();
  return false;
#else
  status_ = MagnetometerStatus{};
  strlcpy(status_.bus, kPico2I2cBusName, sizeof(status_.bus));
  status_.calibrated = false;
  strlcpy(status_.calibration_state, "uncalibrated", sizeof(status_.calibration_state));
  wire_addr_ = 0;
  configured_ = false;
  bus_ready_ = false;
  detect_complete_ = false;
  probe_index_ = 0;
  setStatus("scanning", false);
  return beginBus();
#endif
}

bool TroykaMagSensor::stepDetect() {
#if !ENABLE_TROYKA_IMU_MAG
  return true;
#else
  if (detect_complete_) return true;
  if (!bus_ready_ && !beginBus()) {
    finishDetectNotFound();
    return true;
  }
  if (probe_index_ >= kAllowedWireAddrCount) {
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
#endif
}

bool TroykaMagSensor::begin() {
#if !ENABLE_TROYKA_IMU_MAG
  status_ = MagnetometerStatus{};
  setStatus("not_detected", false);
  return false;
#else
  if (!startDetect()) return false;
  while (!stepDetect()) {
  }
  return status_.present;
#endif
}

float TroykaMagSensor::convertUt(const int16_t raw) const {
  return (static_cast<float>(raw) / kSens4Gauss) * 100.0f;
}

bool TroykaMagSensor::readMeasurement(const uint8_t wire_addr, int16_t& x, int16_t& y, int16_t& z) {
  const uint8_t reg = static_cast<uint8_t>(0x80 | kOutXL);
  const int written = i2c_write_timeout_us(kI2c, wire_addr, &reg, 1, true, kI2cCmdTimeoutUs);
  if (written != 1) return false;

  uint8_t buf[6] = {};
  const int read = i2c_read_timeout_us(kI2c, wire_addr, buf, sizeof(buf), false, kI2cCmdTimeoutUs);
  if (read != static_cast<int>(sizeof(buf))) return false;

  x = static_cast<int16_t>((buf[1] << 8) | buf[0]);
  y = static_cast<int16_t>((buf[3] << 8) | buf[2]);
  z = static_cast<int16_t>((buf[5] << 8) | buf[4]);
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
#if !ENABLE_TROYKA_IMU_MAG
  (void)now_ms;
  return false;
#else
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
#endif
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
