#include "lora_json_link.h"
#include "event_log.h"
#include "hardware_config.h"
#include "protocol_constants.h"
#include "m19_binary_ping.h"
#include "m19_loopback.h"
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
  bandwidth_khz_ = kLoraBandwidthKhz;
  spreading_factor_ = kLoraSpreadingFactor;
  coding_rate_ = kLoraCodingRate;
  preamble_len_ = kLoraPreambleLen;
  const int state = radio_->begin(kLoraFreqMhz, bandwidth_khz_, spreading_factor_, coding_rate_,
                                  kLoraSyncWord, kLoraTxPowerDbm, preamble_len_, kLoraTcxoVoltage);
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
  const unsigned long t0 = millis();
  const int state = radio_->transmit(payload);
  last_tx_duration_ms_ = millis() - t0;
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

bool LoraJsonLink::sendBinary(const uint8_t* data, const size_t len, const char* type_hint) {
  if (!ready_ || !radio_ || !data || len == 0) return false;
  if (len > kMaxLoraPacketBytes) {
    ++tx_reject_;
    last_oversized_type_ = type_hint ? type_hint : "bin";
    last_oversized_size_ = len;
    return false;
  }
  const unsigned long t0 = millis();
  const int state = radio_->transmit(data, len);
  last_tx_duration_ms_ = millis() - t0;
  if (state != RADIOLIB_ERR_NONE) {
    ++tx_fail_;
    last_error_ = String("tx_bin: ") + state;
    resumeReceive();
    return false;
  }
  ++tx_count_;
  ++tx_done_count_;
  tx_bytes_ += len;
  last_tx_ = String("bin:") + (type_hint ? type_hint : "") + ":" + String(len);
  g_lora_packet_flag = false;
  resumeReceive();
  return true;
}

bool LoraJsonLink::applyModemParams(const float bandwidth_khz, const uint8_t spreading_factor,
                                    const uint8_t coding_rate, const uint16_t preamble_len) {
  if (!ready_ || !radio_) return false;
  // Frequency and TX power intentionally unchanged (operator defaults).
  int st = radio_->setBandwidth(bandwidth_khz);
  if (st != RADIOLIB_ERR_NONE) {
    last_error_ = String("setBandwidth: ") + st;
    return false;
  }
  st = radio_->setSpreadingFactor(spreading_factor);
  if (st != RADIOLIB_ERR_NONE) {
    last_error_ = String("setSpreadingFactor: ") + st;
    return false;
  }
  st = radio_->setCodingRate(coding_rate);
  if (st != RADIOLIB_ERR_NONE) {
    last_error_ = String("setCodingRate: ") + st;
    return false;
  }
  st = radio_->setPreambleLength(preamble_len);
  if (st != RADIOLIB_ERR_NONE) {
    last_error_ = String("setPreambleLength: ") + st;
    // Non-fatal on some builds — keep other params.
  }
  bandwidth_khz_ = bandwidth_khz;
  spreading_factor_ = spreading_factor;
  coding_rate_ = coding_rate;
  preamble_len_ = preamble_len;
  resumeReceive();
  if (log_) log_->info("lora", "modem_params_applied");
  return true;
}

LoraJsonLink::CadResult LoraJsonLink::scanChannelActivity() {
  if (!ready_ || !radio_) return CadResult::Unavailable;
  ++cad_attempt_count_;
  const int16_t state = radio_->scanChannel();
  resumeReceive();
  if (state == RADIOLIB_CHANNEL_FREE) {
    ++cad_clear_count_;
    return CadResult::Free;
  }
  if (state == RADIOLIB_LORA_DETECTED || state == RADIOLIB_PREAMBLE_DETECTED) {
    ++cad_busy_count_;
    return CadResult::Busy;
  }
  // Unexpected CAD status — treat as soft-LBT fallback trigger.
  last_error_ = String("cad: ") + state;
  return CadResult::Error;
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

void LoraJsonLink::dispatchBinaryAsJson(const uint8_t* data, const size_t len, const int rssi,
                                        const float snr) {
  uint8_t type = 0;
  uint16_t seq = 0;
  uint8_t flags = 0;
  uint8_t attempt = 0;
  uint16_t ack_tag = 0;
  uint16_t tr_tag = 0;
  uint16_t ts_ms = 0;
  if (!m19UnpackBinPingPong(data, len, &type, &seq, &flags, &attempt, &ack_tag, &tr_tag, &ts_ms)) {
    return;
  }
  JsonDocument doc;
  doc["v"] = 1;
  doc["t"] = (type == kM19BinTypePong) ? kLoraLoopbackPong : kLoraLoopbackPing;
  doc["mid"] = String("b") + String(ack_tag);
  doc["ack"] = String("h") + String(ack_tag);
  doc["ok"] = 1;
  doc["bin"] = 1;
  doc["payload_bytes"] = static_cast<int>(len);
  JsonObject p = doc["p"].to<JsonObject>();
  p["seq"] = seq;
  p["a"] = attempt;
  p["po"] = 0;
  p["flags"] = flags;
  p["tr"] = String(tr_tag, HEX);
  p["ts"] = ts_ms;
  p["ack_tag"] = ack_tag;
  String line;
  serializeJson(doc, line);
  ++rx_count_;
  last_rx_ = line;
  dispatchLine(line, rssi, snr);
}

void LoraJsonLink::processReceivedBytes(const uint8_t* data, const size_t len, const int rssi,
                                         const float snr) {
  last_rssi_ = rssi;
  last_snr_ = snr;
  last_rx_ms_ = millis();
  rx_bytes_ += len;
  if (len > kMaxLoraPacketBytes) {
    if (log_) log_->warn("lora", (String("oversized rx: ") + len).c_str());
  }
  // R6 binary ping/pong — single LoRa packet, no newline framing.
  if (len >= kM19BinPacketLen && data[0] == kM19BinMagic) {
    dispatchBinaryAsJson(data, len, rssi, snr);
    return;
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
  // R7: binary ping/pong may contain 0x00 — never use Arduino String for raw RX.
  uint8_t raw[kMaxLoraPacketBytes];
  size_t packet_len = radio_->getPacketLength();
  if (packet_len == 0 || packet_len > kMaxLoraPacketBytes) {
    packet_len = kMaxLoraPacketBytes;
  }
  const int state = radio_->readData(raw, packet_len);
  if (state == RADIOLIB_ERR_NONE) {
    ++rx_irq_count_;
    last_rssi_ = radio_->getRSSI();
    last_snr_ = radio_->getSNR();
    const size_t len = radio_->getPacketLength(false);
    const size_t use_len = (len > 0 && len <= kMaxLoraPacketBytes) ? len : packet_len;
    processReceivedBytes(raw, use_len, last_rssi_, last_snr_);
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
  doc["bandwidth_khz"] = bandwidth_khz_;
  doc["spreading_factor"] = spreading_factor_;
  doc["coding_rate"] = coding_rate_;
  doc["sync_word"] = kLoraSyncWord;
  doc["tx_power_dbm"] = tx_power_dbm_;
  doc["preamble_len"] = preamble_len_;
  doc["crc_enabled"] = crcEnabled();
  doc["max_packet_bytes"] = kMaxLoraPacketBytes;
  doc["warn_packet_bytes"] = kWarnLoraPacketBytes;
  doc["last_tx_duration_ms"] = last_tx_duration_ms_;
  doc["binary_ping_bytes"] = static_cast<int>(kM19PingBinaryBytes);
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
