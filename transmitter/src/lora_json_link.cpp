#include "lora_json_link.h"



#include "event_log.h"

#include "hardware_config.h"

#include "protocol_constants.h"



namespace {

volatile bool g_lora_packet_flag = false;



#if defined(ESP8266) || defined(ESP32)

  ICACHE_RAM_ATTR

#endif

  void onLoraPacketReceived() {

    g_lora_packet_flag = true;

  }

}  // namespace



void LoraJsonLink::enableBoardPower() {

  pinMode(kVextPin, OUTPUT);

  digitalWrite(kVextPin, LOW);

  delay(10);

}



bool LoraJsonLink::begin(EventLog* log) {

  log_ = log;

  enableBoardPower();

  module_ = new Module(kLoraCsPin, kLoraDio1Pin, kLoraRstPin, kLoraBusyPin);

  radio_ = new SX1262(module_);

  tx_power_dbm_ = kLoraTxPowerDbm;

  const int state = radio_->begin(kLoraFreqMhz, kLoraBandwidthKhz, kLoraSpreadingFactor,

                                  kLoraCodingRate, kLoraSyncWord, kLoraTxPowerDbm,

                                  kLoraPreambleLen, kLoraTcxoVoltage);

  if (state != RADIOLIB_ERR_NONE) {

    last_error_ = String("radio begin: ") + state;

    if (log_) log_->error("lora", last_error_.c_str());

    ready_ = false;

    return false;

  }

  radio_->setPacketReceivedAction(onLoraPacketReceived);

  ready_ = resumeReceive();

  if (log_) log_->info("lora", ready_ ? "SX1262 ready" : "RX start failed");

  return ready_;

}



bool LoraJsonLink::resumeReceive() {

  if (!radio_) return false;

  const int state = radio_->startReceive();

  receiving_ = (state == RADIOLIB_ERR_NONE);

  if (!receiving_ && log_) {

    last_error_ = String("startReceive: ") + state;

    log_->warn("lora", last_error_.c_str());

  }

  return receiving_;

}



bool LoraJsonLink::sendLine(const String& line, const char* type_hint) {

  if (!ready_ || !radio_ || line.length() == 0) return false;

  if (line.length() > kMaxLoraPacketBytes) {

    ++tx_reject_;

    last_oversized_type_ = type_hint ? type_hint : "";

    last_oversized_size_ = line.length();

    last_error_ = String("line too long: ") + line.length();

    if (log_) log_->warn("lora", last_error_.c_str());

    return false;

  }

  if (line.length() > kWarnLoraPacketBytes) {

    ++tx_warn_;

    if (log_) log_->warn("lora", (String("large packet ") + line.length() + "B").c_str());

  }

  String payload = line;

  if (!payload.endsWith("\n")) payload += '\n';

  const int state = radio_->transmit(payload);

  if (state != RADIOLIB_ERR_NONE) {

    ++tx_fail_;

    last_error_ = String("tx: ") + state;

    resumeReceive();

    return false;

  }

  ++tx_count_;

  ++tx_done_count_;

  tx_bytes_ += line.length();

  last_tx_ = line;

  g_lora_packet_flag = false;

  resumeReceive();

  return true;

}



bool LoraJsonLink::available() const { return pending_line_.length() > 0; }



String LoraJsonLink::receiveLine() {

  const String line = pending_line_;

  pending_line_ = "";

  return line;

}



void LoraJsonLink::dispatchLine(const String& line, const int rssi, const float snr) {

  pending_line_ = line;

  if (line_handler_) line_handler_(line, rssi, snr);

}



void LoraJsonLink::processReceivedBytes(const uint8_t* data, const size_t len, const int rssi,

                                         const float snr) {

  last_rssi_ = rssi;

  last_snr_ = snr;

  rx_bytes_ += len;

  if (len > kMaxLoraPacketBytes) {

    if (log_) log_->warn("lora", (String("oversized rx: ") + len).c_str());

  }

  for (size_t i = 0; i < len; ++i) {

    const char c = static_cast<char>(data[i]);

    if (c == '\r') continue;

    if (c == '\n') {

      if (rx_buffer_.length() > 0) {

        ++rx_count_;

        last_rx_ = rx_buffer_;

        dispatchLine(rx_buffer_, rssi, snr);

        rx_buffer_ = "";

      }

      continue;

    }

    if (rx_buffer_.length() < kMaxLoraPacketBytes) rx_buffer_ += c;

  }

}



void LoraJsonLink::update() {

  if (!ready_ || !radio_) return;

  if (!g_lora_packet_flag && digitalRead(kLoraDio1Pin) != HIGH) return;

  ++dio1_irq_count_;

  last_irq_ms_ = millis();

  g_lora_packet_flag = false;



  String raw;

  const int state = radio_->readData(raw);

  if (state == RADIOLIB_ERR_NONE) {

    ++rx_irq_count_;

    last_rssi_ = radio_->getRSSI();

    last_snr_ = radio_->getSNR();

    processReceivedBytes(reinterpret_cast<const uint8_t*>(raw.c_str()), raw.length(), last_rssi_,

                         last_snr_);

  } else if (state == RADIOLIB_ERR_CRC_MISMATCH) {

    ++rx_crc_fail_;

  } else if (state != RADIOLIB_ERR_RX_TIMEOUT) {

    last_error_ = String("rx: ") + state;

  }

  resumeReceive();

}



void LoraJsonLink::resetStats() {

  tx_count_ = rx_count_ = tx_bytes_ = rx_bytes_ = 0;

  tx_fail_ = tx_reject_ = tx_warn_ = rx_crc_fail_ = 0;

  dio1_irq_count_ = rx_irq_count_ = tx_done_count_ = 0;

  last_irq_ms_ = 0;

  last_tx_ = last_rx_ = last_error_ = "";

  last_oversized_type_ = "";

  last_oversized_size_ = 0;

}



void LoraJsonLink::getStatusJson(JsonDocument& doc) const {

  doc["name"] = "sx1262_lora";

  doc["ready"] = ready_;

  doc["receiving"] = receiving_;

  doc["tx_count"] = tx_count_;

  doc["rx_count"] = rx_count_;

  doc["tx_bytes"] = tx_bytes_;

  doc["rx_bytes"] = rx_bytes_;

  doc["tx_fail"] = tx_fail_;

  doc["tx_reject"] = tx_reject_;

  doc["tx_warn"] = tx_warn_;

  doc["rx_crc_fail"] = rx_crc_fail_;

  doc["dio1_interrupt_count"] = dio1_irq_count_;

  doc["lora_rx_irq_count"] = rx_irq_count_;

  doc["lora_tx_done_count"] = tx_done_count_;

  doc["last_irq_ms"] = last_irq_ms_;

  doc["last_rssi"] = last_rssi_;

  doc["last_snr"] = last_snr_;

  doc["last_tx"] = last_tx_;

  doc["last_rx"] = last_rx_;

  doc["last_error"] = last_error_;

  doc["last_oversized_type"] = last_oversized_type_;

  doc["last_oversized_size"] = last_oversized_size_;

  doc["freq_mhz"] = kLoraFreqMhz;

  doc["bandwidth_khz"] = kLoraBandwidthKhz;

  doc["spreading_factor"] = kLoraSpreadingFactor;

  doc["coding_rate"] = kLoraCodingRate;

  doc["sync_word"] = kLoraSyncWord;

  doc["tx_power_dbm"] = tx_power_dbm_;

  doc["preamble_len"] = kLoraPreambleLen;

  doc["crc_enabled"] = crcEnabled();

  doc["max_packet_bytes"] = kMaxLoraPacketBytes;

  doc["warn_packet_bytes"] = kWarnLoraPacketBytes;

}

bool LoraJsonLink::setTxPowerDbm(const int8_t dbm) {
  if (!radio_) return false;
  const int state = radio_->setOutputPower(dbm);
  if (state != RADIOLIB_ERR_NONE) {
    last_error_ = String("setOutputPower: ") + state;
    return false;
  }
  tx_power_dbm_ = dbm;
  return true;
}

