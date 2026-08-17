#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include <RadioLib.h>
class EventLog;
using LoraLineHandler = std::function<void(const String& line, int rssi, float snr)>;
class LoraJsonLink {
 public:
  bool begin(EventLog* log);
  void update();
  bool sendLine(const String& line, const char* type_hint = nullptr);
  bool available() const;
  String receiveLine();
  void getStatusJson(JsonDocument& doc) const;
  void resetStats();
  int lastRssi() const { return last_rssi_; }
  float lastSnr() const { return last_snr_; }
  uint32_t txCount() const { return tx_count_; }
  uint32_t rxCount() const { return rx_count_; }
  uint32_t txBytes() const { return tx_bytes_; }
  uint32_t rxBytes() const { return rx_bytes_; }
  uint32_t dio1InterruptCount() const { return dio1_irq_count_; }
  uint32_t rxIrqCount() const { return rx_irq_count_; }
  uint32_t txDoneCount() const { return tx_done_count_; }
  unsigned long lastIrqMs() const { return last_irq_ms_; }
  bool isReady() const { return ready_; }
  bool crcEnabled() const { return true; }
  bool setTxPowerDbm(int8_t dbm);
  int8_t txPowerDbm() const { return tx_power_dbm_; }
  void setLineHandler(LoraLineHandler handler) { line_handler_ = handler; }

  // M19 R6: raw binary TX + modem reconfig (BW/SF/CR/preamble; freq/power unchanged unless set)
  bool sendBinary(const uint8_t* data, size_t len, const char* type_hint = nullptr);
  bool applyModemParams(float bandwidth_khz, uint8_t spreading_factor, uint8_t coding_rate,
                        uint16_t preamble_len);
  float bandwidthKhz() const { return bandwidth_khz_; }
  uint8_t spreadingFactor() const { return spreading_factor_; }
  uint8_t codingRate() const { return coding_rate_; }
  uint16_t preambleLen() const { return preamble_len_; }
  unsigned long lastTxDurationMs() const { return last_tx_duration_ms_; }

  // M19 R3: SX1262 CAD / soft-LBT helpers
  enum class CadResult : int8_t { Free = 0, Busy = 1, Error = 2, Unavailable = 3 };
  bool cadHardwareAvailable() const { return ready_ && radio_ != nullptr; }
  CadResult scanChannelActivity();
  unsigned long lastRxMs() const { return last_rx_ms_; }
  uint32_t cadAttemptCount() const { return cad_attempt_count_; }
  uint32_t cadBusyCount() const { return cad_busy_count_; }
  uint32_t cadClearCount() const { return cad_clear_count_; }

 private:
  EventLog* log_ = nullptr;
  SX1262* radio_ = nullptr;
  Module* module_ = nullptr;
  String rx_buffer_;
  String pending_line_;
  bool ready_ = false;
  bool receiving_ = false;
  uint32_t tx_count_ = 0;
  uint32_t rx_count_ = 0;
  uint32_t tx_bytes_ = 0;
  uint32_t rx_bytes_ = 0;
  uint32_t tx_fail_ = 0;
  uint32_t tx_reject_ = 0;
  uint32_t tx_warn_ = 0;
  uint32_t rx_crc_fail_ = 0;
  uint32_t dio1_irq_count_ = 0;
  uint32_t rx_irq_count_ = 0;
  uint32_t tx_done_count_ = 0;
  unsigned long last_irq_ms_ = 0;
  unsigned long last_rx_ms_ = 0;
  unsigned long last_tx_duration_ms_ = 0;
  uint32_t cad_attempt_count_ = 0;
  uint32_t cad_busy_count_ = 0;
  uint32_t cad_clear_count_ = 0;
  int last_rssi_ = 0;
  float last_snr_ = 0.0f;
  String last_tx_;
  String last_rx_;
  String last_error_;
  String last_oversized_type_;
  size_t last_oversized_size_ = 0;
  LoraLineHandler line_handler_;
  int8_t tx_power_dbm_ = 14;
  float bandwidth_khz_ = 125.0f;
  uint8_t spreading_factor_ = 7;
  uint8_t coding_rate_ = 5;
  uint16_t preamble_len_ = 8;
  void enableBoardPower();
  bool resumeReceive();
  void processReceivedBytes(const uint8_t* data, size_t len, int rssi, float snr);
  void dispatchLine(const String& line, int rssi, float snr);
  void dispatchBinaryAsJson(const uint8_t* data, size_t len, int rssi, float snr);
};
