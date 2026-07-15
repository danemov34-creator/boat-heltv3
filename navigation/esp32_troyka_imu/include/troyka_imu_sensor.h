#pragma once

#include "imu_types.h"
#include "troyka_mag_sensor.h"

// Troyka IMU 10-DOF v2: LIS331DLH + I3G4250D + LIS3MDL (mag via TroykaMagSensor).
class TroykaImuSensor {
 public:
  bool begin();
  bool read(unsigned long now_ms, const MagnetometerStatus& mag);
  void resetStats();
  const ImuStatus& status() const { return status_; }

 private:
  bool ensureBus();
  bool probeDevice(uint8_t addr, uint8_t who_reg, uint8_t who_value, uint8_t& found_addr,
                    const uint8_t* candidates, size_t n);
  bool configureAccel(uint8_t addr);
  bool configureGyro(uint8_t addr);
  bool readAccelMs2(float& ax, float& ay, float& az);
  bool readGyroDps(float& gx, float& gy, float& gz);
  bool readXyzRaw(uint8_t addr, int16_t& x, int16_t& y, int16_t& z);
  bool readRegister(uint8_t addr, uint8_t reg, uint8_t& value);
  bool writeRegister(uint8_t addr, uint8_t reg, uint8_t value);
  void fuse(unsigned long now_ms, float ax, float ay, float az, float gx, float gy, float gz,
            const MagnetometerStatus& mag);
  void applyMagOnlyYaw(const MagnetometerStatus& mag);
  void setStatus(const char* status, bool ok);

  ImuStatus status_{};
  bool bus_ready_ = false;
  bool configured_ = false;
  unsigned long last_fuse_ms_ = 0;
  float roll_rad_ = 0.0f;
  float pitch_rad_ = 0.0f;
  float yaw_rad_ = 0.0f;
  bool attitude_init_ = false;

  static constexpr uint8_t kWhoAmI = 0x0F;
  static constexpr uint8_t kCtrlReg1 = 0x20;
  static constexpr uint8_t kCtrlReg4 = 0x23;
  static constexpr uint8_t kOutXl = 0x28;

  static constexpr uint8_t kAccelWho = 0x32;  // LIS331DLH
  static constexpr uint8_t kGyroWho = 0xD3;   // I3G4250D / L3G4200D family
  static constexpr float kSens2g = 1.0f * 4.0f / 65536.0f;  // g / LSB (±2g)
  static constexpr float kSens250Dps = 0.00875f;            // deg/s / LSB
  static constexpr float kGravity = 9.80665f;
  static constexpr float kAlpha = 0.98f;  // complementary: gyro trust
};
