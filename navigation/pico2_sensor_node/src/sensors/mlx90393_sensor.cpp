#include "sensors/mlx90393_sensor.h"

#include "sensor_config.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#if PICO2_MLX90393_SPI
#include <SPI.h>
#else
#include <hardware/gpio.h>
#include <hardware/i2c.h>
#endif

namespace {

#if !PICO2_MLX90393_SPI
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
#endif

}  // namespace

float computeMagnitudeUt(const float x_uT, const float y_uT, const float z_uT) {
  return sqrtf(x_uT * x_uT + y_uT * y_uT + z_uT * z_uT);
}

void Mlx90393Sensor::setStatus(const char* status, const bool ok) {
  strlcpy(status_.status, status, sizeof(status_.status));
  status_.ok = ok;
}

bool Mlx90393Sensor::transceive(const uint8_t wire_addr, const uint8_t* tx, const size_t tx_len,
                                uint8_t* rx, const size_t rx_len, const uint8_t interdelay_ms,
                                uint8_t* status_out) {
#if !ENABLE_MLX90393_ON_PICO2
  (void)wire_addr;
  (void)tx;
  (void)tx_len;
  (void)rx;
  (void)rx_len;
  (void)interdelay_ms;
  (void)status_out;
  return false;
#elif PICO2_MLX90393_SPI
  (void)wire_addr;
  if (!bus_ready_) return false;

  SPI.beginTransaction(SPISettings(PICO2_SPI_FREQ_HZ, MSBFIRST, SPI_MODE3));
  digitalWrite(PICO2_SPI_CS_PIN, LOW);
  for (size_t i = 0; i < tx_len; ++i) {
    SPI.transfer(tx[i]);
  }
  if (interdelay_ms > 0) {
    delay(interdelay_ms);
  } else {
    delayMicroseconds(100);
  }

  const uint8_t st = SPI.transfer(0x00);
  if (status_out) *status_out = st;
  if (rx && rx_len > 0) {
    for (size_t i = 0; i < rx_len; ++i) {
      rx[i] = SPI.transfer(0x00);
    }
  }
  digitalWrite(PICO2_SPI_CS_PIN, HIGH);
  SPI.endTransaction();
  return true;
#else
  if (!bus_ready_) return false;
  if (tx_len > 0) {
    const int written =
        i2c_write_timeout_us(kI2c, wire_addr, tx, tx_len, false, kI2cCmdTimeoutUs);
    if (written != static_cast<int>(tx_len)) return false;
  }
  if (interdelay_ms > 0) {
    delay(interdelay_ms);
  } else {
    delayMicroseconds(100);
  }

  if (rx && rx_len > 0) {
    uint8_t buf[10] = {};
    if (rx_len > sizeof(buf) - 1) return false;
    const int read =
        i2c_read_timeout_us(kI2c, wire_addr, buf, rx_len + 1, false, kI2cCmdTimeoutUs);
    if (read != static_cast<int>(rx_len + 1)) return false;
    if (status_out) *status_out = buf[0];
    memcpy(rx, buf + 1, rx_len);
  } else {
    uint8_t st = 0;
    const int read = i2c_read_timeout_us(kI2c, wire_addr, &st, 1, false, kI2cCmdTimeoutUs);
    if (read != 1) return false;
    if (status_out) *status_out = st;
  }
  return true;
#endif
}

bool Mlx90393Sensor::sendCommand(const uint8_t wire_addr, const uint8_t cmd, uint8_t* status_out) {
  return transceive(wire_addr, &cmd, 1, nullptr, 0, 0, status_out);
}

bool Mlx90393Sensor::writeRegister(const uint8_t wire_addr, const uint8_t reg, const uint16_t value) {
  const uint8_t tx[4] = {kCmdWriteReg,
                         static_cast<uint8_t>((value >> 8) & 0xFF),
                         static_cast<uint8_t>(value & 0xFF),
                         static_cast<uint8_t>((reg & 0x3F) << 2)};
  uint8_t st = 0;
  if (!transceive(wire_addr, tx, sizeof(tx), nullptr, 0, 0, &st)) return false;
  return (st & kStatusError) == 0;
}

bool Mlx90393Sensor::probeAddress(const uint8_t wire_addr) {
  uint8_t st = 0;
  if (!sendCommand(wire_addr, kCmdNop, &st)) return false;
  return (st & kStatusError) == 0;
}

bool Mlx90393Sensor::probeDevice() {
#if PICO2_MLX90393_SPI
  return probeAddress(0);
#else
  for (size_t i = 0; i < kAllowedWireAddrCount; ++i) {
    if (probeAddress(kAllowedWireAddrs[i])) return true;
  }
  return false;
#endif
}

bool Mlx90393Sensor::configureDefaults(const uint8_t wire_addr) {
  uint8_t st = 0;
  sendCommand(wire_addr, kCmdExit, &st);
  delay(1);
  if (!sendCommand(wire_addr, kCmdReset, &st)) return false;
  delay(10);
  if (!sendCommand(wire_addr, kCmdNop, &st)) return false;
  if (st & kStatusError) return false;
  return writeRegister(wire_addr, kRegAc, 0x000C);
}

bool Mlx90393Sensor::ensureBus() {
  if (bus_ready_) return true;
  return beginBus();
}

size_t Mlx90393Sensor::scanAllAddresses(uint8_t* out, const size_t max_out) {
#if !ENABLE_MLX90393_ON_PICO2
  (void)out;
  (void)max_out;
  return 0;
#else
  if (!ensureBus()) return 0;
#if PICO2_MLX90393_SPI
  if (max_out == 0) return 0;
  if (!probeDevice()) return 0;
  out[0] = kSpiPresenceMarker;
  return 1;
#else
  size_t count = 0;
  for (size_t i = 0; i < kAllowedWireAddrCount && count < max_out; ++i) {
    const uint8_t addr = kAllowedWireAddrs[i];
    if (probeAddress(addr)) out[count++] = addr;
  }
  return count;
#endif
#endif
}

size_t Mlx90393Sensor::rawI2cScan(uint8_t* out, const size_t max_out, uint8_t* sda_level,
                                  uint8_t* scl_level) {
#if !ENABLE_MLX90393_ON_PICO2 || PICO2_MLX90393_SPI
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

bool Mlx90393Sensor::beginBus() {
#if !ENABLE_MLX90393_ON_PICO2
  return false;
#elif PICO2_MLX90393_SPI
  if (bus_ready_) return true;
  pinMode(PICO2_SPI_CS_PIN, OUTPUT);
  digitalWrite(PICO2_SPI_CS_PIN, HIGH);
  SPI.setRX(PICO2_SPI_MISO_PIN);
  SPI.setTX(PICO2_SPI_MOSI_PIN);
  SPI.setSCK(PICO2_SPI_SCK_PIN);
  SPI.begin();
  bus_ready_ = true;
  return true;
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

void Mlx90393Sensor::finishDetectNotFound() {
  status_.present = false;
  status_.address = 0;
  status_.address_str[0] = '\0';
  configured_ = false;
  detect_complete_ = true;
  setStatus("not_detected", false);
}

bool Mlx90393Sensor::startDetect() {
#if !ENABLE_MLX90393_ON_PICO2
  finishDetectNotFound();
  return false;
#else
  status_ = MagnetometerStatus{};
#if PICO2_MLX90393_SPI
  strlcpy(status_.bus, kPico2SpiBusName, sizeof(status_.bus));
#else
  strlcpy(status_.bus, kPico2I2cBusName, sizeof(status_.bus));
#endif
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

bool Mlx90393Sensor::stepDetect() {
#if !ENABLE_MLX90393_ON_PICO2
  return true;
#else
  if (detect_complete_) return true;
  if (!bus_ready_ && !beginBus()) {
    finishDetectNotFound();
    return true;
  }

#if PICO2_MLX90393_SPI
  if (probe_index_ > 0) {
    finishDetectNotFound();
    return true;
  }
  probe_index_ = 1;
  if (!probeDevice()) return false;
  if (!configureDefaults(0)) return false;

  wire_addr_ = 0;
  status_.present = true;
  status_.address = 0;
  strlcpy(status_.address_str, "spi", sizeof(status_.address_str));
  configured_ = true;
  detect_complete_ = true;
  setStatus("ok", true);
  return true;
#else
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
#endif
}

bool Mlx90393Sensor::begin() {
#if !ENABLE_MLX90393_ON_PICO2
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

float Mlx90393Sensor::convertUt(const int16_t raw) const {
  return static_cast<float>(raw) * 0.161f;
}

bool Mlx90393Sensor::readMeasurement(const uint8_t wire_addr, int16_t& t, int16_t& x, int16_t& y,
                                     int16_t& z) {
  uint8_t st = 0;
  const uint8_t start_cmd = static_cast<uint8_t>(kCmdStartMeas | kAxisAll);
  if (!sendCommand(wire_addr, start_cmd, &st)) return false;
  if (st & kStatusError) return false;

  const uint8_t read_cmd = static_cast<uint8_t>(kCmdReadMeas | kAxisAll);
  uint8_t data[8] = {};
  if (!transceive(wire_addr, &read_cmd, 1, data, sizeof(data), 10, &st)) return false;
  if (st & kStatusError) return false;

  t = static_cast<int16_t>((data[0] << 8) | data[1]);
  x = static_cast<int16_t>((data[2] << 8) | data[3]);
  y = static_cast<int16_t>((data[4] << 8) | data[5]);
  z = static_cast<int16_t>((data[6] << 8) | data[7]);
  return true;
}

void Mlx90393Sensor::updateStatusFromRead(const unsigned long now_ms, const float x, const float y,
                                          const float z, const float temp_c) {
  status_.x_uT = x;
  status_.y_uT = y;
  status_.z_uT = z;
  status_.magnitude_uT = computeMagnitudeUt(x, y, z);
  status_.temperature_c = temp_c;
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

bool Mlx90393Sensor::read(const unsigned long now_ms) {
#if !ENABLE_MLX90393_ON_PICO2
  (void)now_ms;
  return false;
#else
  if (status_.bus[0] == '\0' || !configured_) return false;

  int16_t t = 0;
  int16_t x = 0;
  int16_t y = 0;
  int16_t z = 0;
  if (!readMeasurement(wire_addr_, t, x, y, z)) {
    ++status_.read_errors;
    setStatus("read_error", false);
    if (status_.last_read_ms > 0) {
      status_.age_ms = now_ms - status_.last_read_ms;
    }
    return false;
  }

  ++status_.samples;
  const float temp_c = static_cast<float>(t) * 0.0625f;
  updateStatusFromRead(now_ms, convertUt(x), convertUt(y), convertUt(z), temp_c);
  return true;
#endif
}

unsigned long Mlx90393Sensor::lastSampleAgeMs(const unsigned long now_ms) const {
  if (status_.last_read_ms == 0) return 0;
  return now_ms - status_.last_read_ms;
}

void Mlx90393Sensor::refreshAge(const unsigned long now_ms) {
  if (status_.last_read_ms > 0) {
    status_.age_ms = now_ms - status_.last_read_ms;
    if (status_.present && status_.age_ms > kMagStaleTimeoutMs &&
        strcmp(status_.status, "not_detected") != 0) {
      setStatus("stale", false);
    }
  }
}

void Mlx90393Sensor::resetStats() {
  status_.samples = 0;
  status_.read_errors = 0;
  status_.config_errors = 0;
}

bool Mlx90393Sensor::runBusDebug(MagBusDebug* out) {
#if !ENABLE_MLX90393_ON_PICO2
  (void)out;
  return false;
#else
  if (!out) return false;
  *out = MagBusDebug{};
  if (!ensureBus()) return false;
  out->bus_ready = true;

#if PICO2_MLX90393_SPI
  pinMode(PICO2_SPI_MISO_PIN, INPUT_PULLUP);
  out->miso_idle = static_cast<uint8_t>(digitalRead(PICO2_SPI_MISO_PIN));
  out->cs_pin_level = static_cast<uint8_t>(digitalRead(PICO2_SPI_CS_PIN));

  const uint8_t nop = kCmdNop;
  out->nop_xfer_ok =
      transceive(0, &nop, 1, out->nop_rx, sizeof(out->nop_rx), 0, &out->nop_status);

  const uint8_t exit_cmd = kCmdExit;
  uint8_t ignored = 0;
  sendCommand(0, exit_cmd, &ignored);

  const uint8_t reset = kCmdReset;
  out->reset_xfer_ok = transceive(0, &reset, 1, nullptr, 0, 10, &out->reset_status);

  const uint8_t nop2 = kCmdNop;
  out->nop2_xfer_ok = transceive(0, &nop2, 1, nullptr, 0, 0, &out->nop2_status);
#else
  uint8_t st = 0;
  out->nop_xfer_ok = probeAddress(kAllowedWireAddrs[0]);
  out->nop_status = st;
  (void)out->nop_rx;
#endif
  return true;
#endif
}
