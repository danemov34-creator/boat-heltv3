#include "troyka_imu_sensor.h"

#include "sensor_config.h"

#include <Wire.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr uint8_t kAccelAddrs[] = {0x18, 0x19};
constexpr uint8_t kGyroAddrs[] = {0x68, 0x69};

float wrapPi(float a) {
  while (a > static_cast<float>(M_PI)) a -= 2.0f * static_cast<float>(M_PI);
  while (a < -static_cast<float>(M_PI)) a += 2.0f * static_cast<float>(M_PI);
  return a;
}

float wrapDeg360(float deg) {
  while (deg >= 360.0f) deg -= 360.0f;
  while (deg < 0.0f) deg += 360.0f;
  return deg;
}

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

bool i2cAck(const uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

}  // namespace

void TroykaImuSensor::setStatus(const char* status, const bool ok) {
  strlcpy(status_.status, status, sizeof(status_.status));
  status_.ok = ok;
}

bool TroykaImuSensor::readRegister(const uint8_t addr, const uint8_t reg, uint8_t& value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(static_cast<int>(addr), 1) != 1) return false;
  value = static_cast<uint8_t>(Wire.read());
  return true;
}

bool TroykaImuSensor::writeRegister(const uint8_t addr, const uint8_t reg, const uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool TroykaImuSensor::ensureBus() {
  if (bus_ready_) return true;
  recoverI2cBus(ESP32_I2C_SDA_PIN, ESP32_I2C_SCL_PIN);
  Wire.begin(ESP32_I2C_SDA_PIN, ESP32_I2C_SCL_PIN);
  Wire.setClock(ESP32_I2C_FREQ_HZ);
  delay(10);
  bus_ready_ = true;
  return true;
}

bool TroykaImuSensor::probeDevice(const uint8_t /*unused*/, const uint8_t who_reg,
                                  const uint8_t who_value, uint8_t& found_addr,
                                  const uint8_t* candidates, const size_t n) {
  for (size_t i = 0; i < n; ++i) {
    const uint8_t addr = candidates[i];
    if (!i2cAck(addr)) continue;
    uint8_t who = 0;
    if (readRegister(addr, who_reg, who) && who == who_value) {
      found_addr = addr;
      return true;
    }
  }
  // Soft accept: ACK only (some modules report unexpected WHO_AM_I).
  for (size_t i = 0; i < n; ++i) {
    const uint8_t addr = candidates[i];
    if (!i2cAck(addr)) continue;
    found_addr = addr;
    return true;
  }
  return false;
}

bool TroykaImuSensor::configureAccel(const uint8_t addr) {
  // XYZ enable + normal power mode (PM0).
  if (!writeRegister(addr, kCtrlReg1, 0x27)) return false;
  // ±2g
  if (!writeRegister(addr, kCtrlReg4, 0x00)) return false;
  delay(5);
  return true;
}

bool TroykaImuSensor::configureGyro(const uint8_t addr) {
  // Power on + XYZ enable.
  if (!writeRegister(addr, kCtrlReg1, 0x0F)) return false;
  // ±250 dps
  if (!writeRegister(addr, kCtrlReg4, 0x00)) return false;
  delay(5);
  return true;
}

bool TroykaImuSensor::readXyzRaw(const uint8_t addr, int16_t& x, int16_t& y, int16_t& z) {
  Wire.beginTransmission(addr);
  Wire.write(static_cast<uint8_t>(0x80 | kOutXl));
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(static_cast<int>(addr), 6) != 6) return false;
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

bool TroykaImuSensor::readAccelMs2(float& ax, float& ay, float& az) {
  if (!status_.accel_addr) return false;
  int16_t x = 0, y = 0, z = 0;
  if (!readXyzRaw(status_.accel_addr, x, y, z)) return false;
  ax = static_cast<float>(x) * kSens2g * kGravity;
  ay = static_cast<float>(y) * kSens2g * kGravity;
  az = static_cast<float>(z) * kSens2g * kGravity;
  return true;
}

bool TroykaImuSensor::readGyroDps(float& gx, float& gy, float& gz) {
  if (!status_.gyro_addr) return false;
  int16_t x = 0, y = 0, z = 0;
  if (!readXyzRaw(status_.gyro_addr, x, y, z)) return false;
  gx = static_cast<float>(x) * kSens250Dps;
  gy = static_cast<float>(y) * kSens250Dps;
  gz = static_cast<float>(z) * kSens250Dps;
  return true;
}

void TroykaImuSensor::applyMagOnlyYaw(const MagnetometerStatus& mag) {
  if (!(mag.ok && !mag.saturated)) return;
  if ((fabsf(mag.x_uT) + fabsf(mag.y_uT)) < 1.0f) return;
  float yaw = atan2f(mag.y_uT, mag.x_uT) * static_cast<float>(RAD_TO_DEG);
  if (yaw < 0.0f) yaw += 360.0f;
  yaw_rad_ = yaw * static_cast<float>(DEG_TO_RAD);
  status_.yaw_deg = wrapDeg360(yaw);
}

bool TroykaImuSensor::begin() {
  status_ = ImuStatus{};
  if (!ensureBus()) {
    setStatus("bus_fail", false);
    return false;
  }

  uint8_t accel = 0;
  uint8_t gyro = 0;
  const bool accel_found =
      probeDevice(0, kWhoAmI, kAccelWho, accel, kAccelAddrs, sizeof(kAccelAddrs));
  const bool gyro_found = probeDevice(0, kWhoAmI, kGyroWho, gyro, kGyroAddrs, sizeof(kGyroAddrs));

  status_.accel_ok = false;
  status_.gyro_ok = false;
  if (accel_found) {
    status_.accel_addr = accel;
    snprintf(status_.accel_addr_str, sizeof(status_.accel_addr_str), "0x%02X", accel);
    status_.accel_ok = configureAccel(accel);
  }
  if (gyro_found) {
    status_.gyro_addr = gyro;
    snprintf(status_.gyro_addr_str, sizeof(status_.gyro_addr_str), "0x%02X", gyro);
    status_.gyro_ok = configureGyro(gyro);
  }

  configured_ = status_.accel_ok && status_.gyro_ok;
  status_.present = status_.accel_ok || status_.gyro_ok;
  if (!configured_) {
    // Stay usable via magnetometer fallback for yaw.
    setStatus(status_.present ? "partial" : "mag_only", false);
    return status_.present;
  }
  setStatus("ok", true);
  return true;
}

void TroykaImuSensor::fuse(const unsigned long now_ms, const float ax, const float ay,
                           const float az, const float gx, const float gy, const float gz,
                           const MagnetometerStatus& mag) {
  float dt = 0.0f;
  if (last_fuse_ms_ > 0 && now_ms > last_fuse_ms_) {
    dt = static_cast<float>(now_ms - last_fuse_ms_) / 1000.0f;
    if (dt > 0.25f) dt = 0.25f;
  }
  last_fuse_ms_ = now_ms;

  const float accel_norm = sqrtf(ax * ax + ay * ay + az * az);
  float accel_roll = roll_rad_;
  float accel_pitch = pitch_rad_;
  if (accel_norm > 1.0f) {
    accel_roll = atan2f(ay, az);
    accel_pitch = atan2f(-ax, sqrtf(ay * ay + az * az));
  }

  if (!attitude_init_) {
    roll_rad_ = accel_roll;
    pitch_rad_ = accel_pitch;
    if (mag.ok && !mag.saturated) {
      const float cos_r = cosf(roll_rad_);
      const float sin_r = sinf(roll_rad_);
      const float cos_p = cosf(pitch_rad_);
      const float sin_p = sinf(pitch_rad_);
      const float xh = mag.x_uT * cos_p + mag.z_uT * sin_p;
      const float yh =
          mag.x_uT * sin_r * sin_p + mag.y_uT * cos_r - mag.z_uT * sin_r * cos_p;
      yaw_rad_ = atan2f(-yh, xh);
    }
    attitude_init_ = true;
  } else if (dt > 0.0f) {
    const float gx_r = gx * static_cast<float>(DEG_TO_RAD);
    const float gy_r = gy * static_cast<float>(DEG_TO_RAD);
    const float gz_r = gz * static_cast<float>(DEG_TO_RAD);
    const float roll_g = roll_rad_ + gx_r * dt;
    const float pitch_g = pitch_rad_ + gy_r * dt;
    roll_rad_ = kAlpha * roll_g + (1.0f - kAlpha) * accel_roll;
    pitch_rad_ = kAlpha * pitch_g + (1.0f - kAlpha) * accel_pitch;

    float yaw_g = yaw_rad_ + gz_r * dt;
    if (mag.ok && !mag.saturated) {
      const float cos_r = cosf(roll_rad_);
      const float sin_r = sinf(roll_rad_);
      const float cos_p = cosf(pitch_rad_);
      const float sin_p = sinf(pitch_rad_);
      const float mx = mag.x_uT;
      const float my = mag.y_uT;
      const float mz = mag.z_uT;
      const float xh = mx * cos_p + mz * sin_p;
      const float yh = mx * sin_r * sin_p + my * cos_r - mz * sin_r * cos_p;
      const float mag_yaw = atan2f(-yh, xh);
      yaw_rad_ = wrapPi(kAlpha * yaw_g + (1.0f - kAlpha) * mag_yaw);
    } else {
      yaw_rad_ = wrapPi(yaw_g);
    }
  }

  status_.roll_deg = roll_rad_ * static_cast<float>(RAD_TO_DEG);
  status_.pitch_deg = pitch_rad_ * static_cast<float>(RAD_TO_DEG);
  status_.yaw_deg = wrapDeg360(yaw_rad_ * static_cast<float>(RAD_TO_DEG));
}

bool TroykaImuSensor::read(const unsigned long now_ms, const MagnetometerStatus& mag) {
  status_.mag_ok = mag.ok && !mag.saturated;

  float ax = 0, ay = 0, az = 0;
  float gx = 0, gy = 0, gz = 0;
  const bool a_ok = configured_ && readAccelMs2(ax, ay, az);
  const bool g_ok = configured_ && readGyroDps(gx, gy, gz);
  status_.accel_ok = a_ok;
  status_.gyro_ok = g_ok;

  if (a_ok && g_ok) {
    status_.ax = ax;
    status_.ay = ay;
    status_.az = az;
    status_.gx = gx;
    status_.gy = gy;
    status_.gz = gz;
    fuse(now_ms, ax, ay, az, gx, gy, gz, mag);
    ++status_.samples;
    status_.last_read_ms = now_ms;
    status_.age_ms = 0;
    status_.present = true;
    setStatus(status_.mag_ok ? "ok" : "no_mag", true);
    return true;
  }

  // Mag-only (or partial) fallback so UI still gets yaw.
  status_.ax = 0.0f;
  status_.ay = 0.0f;
  status_.az = status_.mag_ok ? 9.81f : 0.0f;
  status_.gx = 0.0f;
  status_.gy = 0.0f;
  status_.gz = 0.0f;
  status_.roll_deg = 0.0f;
  status_.pitch_deg = 0.0f;
  applyMagOnlyYaw(mag);
  ++status_.samples;
  status_.last_read_ms = now_ms;
  status_.age_ms = 0;
  status_.present = status_.mag_ok || status_.accel_ok || status_.gyro_ok;
  if (!a_ok || !g_ok) ++status_.read_errors;
  setStatus(configured_ ? "read_error" : "mag_only", status_.mag_ok);
  return status_.mag_ok;
}

void TroykaImuSensor::resetStats() {
  status_.samples = 0;
  status_.read_errors = 0;
}
