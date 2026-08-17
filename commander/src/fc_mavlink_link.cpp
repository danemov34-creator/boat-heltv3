#include "fc_mavlink_link.h"

#include "ardu_param_safety.h"

#include <string.h>

#include "event_log.h"

namespace {
constexpr uint8_t kMavlinkV2Stx = 0xFD;

constexpr uint32_t kMsgHeartbeat = 0;
constexpr uint32_t kMsgSysStatus = 1;
constexpr uint32_t kMsgGpsRawInt = 24;
constexpr uint32_t kMsgGlobalPositionInt = 33;
constexpr uint32_t kMsgServoOutputRaw = 36;
constexpr uint32_t kMsgRcChannels = 65;
constexpr uint32_t kMsgRequestDataStream = 66;
constexpr uint32_t kMsgManualControl = 69;
constexpr uint32_t kMsgCommandLong = 76;
constexpr uint32_t kMsgCommandAck = 77;
constexpr uint32_t kMsgParamRequestRead = 20;
constexpr uint32_t kMsgParamRequestList = 21;
constexpr uint32_t kMsgParamValue = 22;
constexpr uint32_t kMsgParamSet = 23;
constexpr uint32_t kMsgStatustext = 253;

constexpr uint8_t kCrcHeartbeat = 50;
constexpr uint8_t kCrcSysStatus = 124;
constexpr uint8_t kCrcGpsRawInt = 24;
constexpr uint8_t kCrcGlobalPositionInt = 104;
constexpr uint8_t kCrcServoOutputRaw = 222;
constexpr uint8_t kCrcRcChannels = 118;
constexpr uint8_t kCrcRequestDataStream = 148;
constexpr uint8_t kCrcManualControl = 243;
constexpr uint8_t kCrcCommandLong = 152;
constexpr uint8_t kCrcCommandAck = 143;
constexpr uint8_t kCrcParamRequestRead = 214;
constexpr uint8_t kCrcParamRequestList = 159;
constexpr uint8_t kCrcParamValue = 220;
constexpr uint8_t kCrcParamSet = 84;
constexpr uint8_t kCrcStatustext = 83;

constexpr uint16_t kMavCmdDoSetServo = 183;
constexpr uint16_t kMavCmdDoMotorTest = 209;
constexpr uint16_t kMavCmdPreflightStorage = 245;
constexpr uint16_t kMavCmdSetMessageInterval = 511;

constexpr uint8_t kStreamRcChannels = 3;
constexpr uint8_t kStreamExtendedStatus = 1;
constexpr uint8_t kStreamExtra1 = 10;
constexpr uint8_t kStreamAll = 0;

void writeF32(uint8_t* p, float v) {
  uint32_t u = 0;
  memcpy(&u, &v, sizeof(u));
  p[0] = static_cast<uint8_t>(u & 0xFF);
  p[1] = static_cast<uint8_t>((u >> 8) & 0xFF);
  p[2] = static_cast<uint8_t>((u >> 16) & 0xFF);
  p[3] = static_cast<uint8_t>((u >> 24) & 0xFF);
}

float readF32(const uint8_t* p) {
  uint32_t u = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
               (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
  float f = 0.0f;
  memcpy(&f, &u, sizeof(f));
  return f;
}

constexpr uint8_t kBaseModeArmed = 128;

uint16_t crcAccumulate(uint16_t crc, uint8_t data) {
  data ^= static_cast<uint8_t>(crc & 0xFF);
  data ^= static_cast<uint8_t>(data << 4);
  return static_cast<uint16_t>((crc >> 8) ^ (static_cast<uint16_t>(data) << 8) ^
                               (static_cast<uint16_t>(data) << 3) ^ (data >> 4));
}

uint32_t readU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t readU16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

int16_t readI16(const uint8_t* p) {
  return static_cast<int16_t>(readU16(p));
}

void writeI16(uint8_t* p, const int16_t v) {
  const uint16_t u = static_cast<uint16_t>(v);
  p[0] = static_cast<uint8_t>(u & 0xFF);
  p[1] = static_cast<uint8_t>((u >> 8) & 0xFF);
}

void writeU16le(uint8_t* p, const uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

bool startsWith(const char* s, const char* prefix) {
  if (!s || !prefix) return false;
  while (*prefix) {
    if (*s++ != *prefix++) return false;
  }
  return true;
}

uint8_t crcExtraForMsg(const uint32_t msgid) {
  switch (msgid) {
    case kMsgHeartbeat:
      return kCrcHeartbeat;
    case kMsgSysStatus:
      return kCrcSysStatus;
    case kMsgGpsRawInt:
      return kCrcGpsRawInt;
    case kMsgGlobalPositionInt:
      return kCrcGlobalPositionInt;
    case kMsgServoOutputRaw:
      return kCrcServoOutputRaw;
    case kMsgRcChannels:
      return kCrcRcChannels;
    case kMsgRequestDataStream:
      return kCrcRequestDataStream;
    case kMsgManualControl:
      return kCrcManualControl;
    case kMsgCommandLong:
      return kCrcCommandLong;
    case kMsgCommandAck:
      return kCrcCommandAck;
    case kMsgParamRequestRead:
      return kCrcParamRequestRead;
    case kMsgParamRequestList:
      return kCrcParamRequestList;
    case kMsgParamValue:
      return kCrcParamValue;
    case kMsgParamSet:
      return kCrcParamSet;
    case kMsgStatustext:
      return kCrcStatustext;
    default:
      return 0;
  }
}

void copyParamId(char* dest, const uint8_t* src, size_t n) {
  size_t i = 0;
  for (; i < n && i < 16 && src[i]; ++i) dest[i] = static_cast<char>(src[i]);
  dest[i] = '\0';
}
}  // namespace

uint16_t FcMavlinkLink::mavlinkCrc(const uint8_t* data, const size_t len, const uint8_t crc_extra) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; ++i) crc = crcAccumulate(crc, data[i]);
  if (crc_extra) crc = crcAccumulate(crc, crc_extra);
  return crc;
}

bool FcMavlinkLink::begin(EventLog* log) {
  log_ = log;
  status_ = FcMavlinkStatus{};
  status_.enabled = kFcMavlinkEnabled;
  status_.uart_num = kFcUartNum;
  status_.tx_pin = kFcUartTxPin;
  status_.rx_pin = kFcUartRxPin;
  status_.baud = kFcUartBaud;
  param_count_ = 0;
  live_ = FcArduLive{};

  if (!kFcMavlinkEnabled) return false;

  if (kFcUartNum < 0 || kFcUartNum > 2) {
    status_.last_error = "invalid_uart_num";
    if (log_) log_->warn("fc", "fc_uart_begin_failed");
    return false;
  }

  serial_ = new HardwareSerial(kFcUartNum);
  serial_->begin(kFcUartBaud, SERIAL_8N1, kFcUartRxPin, kFcUartTxPin);
  uart_ready_ = true;
  if (log_) log_->info("fc", "fc_uart_begin_ok");
  return true;
}

void FcMavlinkLink::resetStats() {
  status_.rx_count = 0;
  status_.rx_bytes = 0;
  status_.parse_errors = 0;
  status_.dropped_frames = 0;
  status_.last_status_text = "";
  status_.last_error = "";
  logged_heartbeat_ = false;
}

void FcMavlinkLink::logInfoOnce(const char* msg) {
  if (!log_ || logged_heartbeat_) return;
  log_->info("fc", msg);
  logged_heartbeat_ = true;
}

void FcMavlinkLink::updateConnection(const unsigned long now_ms) {
  if (!status_.enabled) return;
  if (status_.last_heartbeat_ms == 0) {
    status_.connected = false;
    status_.heartbeat_age_ms = 0;
    return;
  }
  status_.heartbeat_age_ms =
      now_ms >= status_.last_heartbeat_ms ? now_ms - status_.last_heartbeat_ms : 0;
  const bool connected = status_.heartbeat_age_ms <= kFcHeartbeatTimeoutMs;
  if (connected && !was_connected_) {
    if (log_) log_->info("fc", "fc_mavlink_connected");
  } else if (!connected && was_connected_) {
    if (log_) log_->warn("fc", "fc_mavlink_lost");
  }
  status_.connected = connected;
  was_connected_ = connected;

  if (params_fetch_active_ && params_fetch_start_ms_ > 0 &&
      (now_ms - params_fetch_start_ms_) > 45000) {
    params_fetch_active_ = false;
    if (log_) log_->warn("fc", "param_fetch_timeout");
  }
}

bool FcMavlinkLink::keepParamId(const char* id) {
  if (!id || !id[0]) return false;
  if (startsWith(id, "ARMING")) return true;
  if (startsWith(id, "FRAME")) return true;
  if (startsWith(id, "RCMAP")) return true;
  if (startsWith(id, "SERIAL")) return true;
  if (startsWith(id, "SERVO")) return true;
  // RC / RC1..RC16 / RC_OPTIONS (exclude unrelated RCx that are not RC calib)
  if (startsWith(id, "RC")) {
    if (id[2] == '\0' || id[2] == '_') return true;
    if (id[2] >= '0' && id[2] <= '9') return true;
  }
  return false;
}

bool FcMavlinkLink::paramMatchesGroup(const char* id, const char* group) {
  if (!group || !group[0] || strcmp(group, "all") == 0) return true;
  if (strcmp(group, "ARMING") == 0) return startsWith(id, "ARMING");
  if (strcmp(group, "FRAME") == 0) return startsWith(id, "FRAME");
  if (strcmp(group, "RCMAP") == 0) return startsWith(id, "RCMAP");
  if (strcmp(group, "SERIAL") == 0) return startsWith(id, "SERIAL");
  if (strcmp(group, "SERVO") == 0) return startsWith(id, "SERVO");
  if (strcmp(group, "RC") == 0) {
    if (startsWith(id, "RCMAP")) return false;
    return startsWith(id, "RC");
  }
  return true;
}

void FcMavlinkLink::upsertParam(const char* id, const float value, const uint8_t type,
                                const uint16_t index) {
  if (!keepParamId(id)) return;
  for (uint16_t i = 0; i < param_count_; ++i) {
    if (strcmp(params_[i].id, id) == 0) {
      params_[i].value = value;
      params_[i].type = type;
      params_[i].index = index;
      return;
    }
  }
  if (param_count_ >= kMaxStoredParams) return;
  strlcpy(params_[param_count_].id, id, sizeof(params_[param_count_].id));
  params_[param_count_].value = value;
  params_[param_count_].type = type;
  params_[param_count_].index = index;
  ++param_count_;
}

const FcParamEntry* FcMavlinkLink::findParam(const char* id) const {
  if (!id) return nullptr;
  for (uint16_t i = 0; i < param_count_; ++i) {
    if (strcmp(params_[i].id, id) == 0) return &params_[i];
  }
  return nullptr;
}

void FcMavlinkLink::handleFrame(const uint8_t* payload, const uint8_t len, const uint32_t msgid,
                                const uint8_t sysid, const uint8_t compid,
                                const unsigned long now_ms) {
  ++status_.rx_count;

  switch (msgid) {
    case kMsgHeartbeat:
      if (len >= 9) {
        status_.custom_mode = readU32(payload);
        status_.vehicle_type = payload[4];
        status_.autopilot = payload[5];
        status_.base_mode = payload[6];
        status_.system_status = payload[7];
        status_.armed = (status_.base_mode & kBaseModeArmed) != 0;
        status_.mav_sysid = sysid;
        status_.mav_compid = compid;
        status_.last_heartbeat_ms = now_ms;
        logInfoOnce("fc_mavlink_heartbeat_seen");
      }
      break;
    case kMsgSysStatus:
      if (len >= 36) {
        const uint16_t mv = readU16(payload + 14);
        if (mv != UINT16_MAX && mv > 0) status_.battery_voltage_v = mv / 1000.0f;
        const int16_t ca = readI16(payload + 16);
        if (ca != -1) status_.battery_current_a = ca / 100.0f;
        if (len > 35) {
          const int8_t pct = static_cast<int8_t>(payload[35]);
          if (pct >= 0 && pct <= 100) status_.battery_remaining_pct = pct;
        }
      }
      break;
    case kMsgGpsRawInt:
      if (len >= 30) {
        status_.gps_fix_type = payload[28];
        status_.gps_sats = payload[29];
      }
      break;
    case kMsgGlobalPositionInt:
      (void)len;
      break;
    case kMsgParamValue:
      if (len >= 25) {
        const float value = readF32(payload);
        const uint16_t count = readU16(payload + 4);
        const uint16_t index = readU16(payload + 6);
        char id[17];
        copyParamId(id, payload + 8, 16);
        const uint8_t type = payload[24];
        fc_param_total_ = count;
        if (index != 65535) {
          ++fc_param_seen_;
          if (index + 1 >= count) params_fetch_active_ = false;
        } else {
          params_fetch_active_ = false;
        }
        upsertParam(id, value, type, index);
      }
      break;
    case kMsgRcChannels:
      if (len >= 42) {
        live_.rc_count = payload[4];
        for (int i = 0; i < 18; ++i) live_.rc[i] = readU16(payload + 5 + i * 2);
        live_.rc_rssi = payload[41];
        live_.rc_ms = now_ms;
      }
      break;
    case kMsgServoOutputRaw:
      if (len >= 37) {
        live_.servo_port = payload[4];
        for (int i = 0; i < 16; ++i) live_.servo[i] = readU16(payload + 5 + i * 2);
        live_.servo_ms = now_ms;
      }
      break;
    case kMsgCommandAck:
      if (len >= 3) {
        last_ack_.valid = true;
        last_ack_.command = readU16(payload);
        last_ack_.result = payload[2];
        last_ack_.rx_ms = now_ms;
        if (log_) {
          if (last_ack_.result == 0) {
            log_->info("fc", "bench_command_ack");
          } else {
            log_->warn("fc", "bench_command_denied");
          }
        }
      }
      break;
    case kMsgStatustext:
      if (len >= 51) {
        char text[51];
        memcpy(text, payload + 1, 50);
        text[50] = '\0';
        status_.last_status_text = text;
        if (log_) log_->info("fc", "fc_status_text");
      }
      break;
    default:
      break;
  }
}

bool FcMavlinkLink::writeFrame(const uint32_t msgid, const uint8_t* payload,
                               const uint8_t payload_len, const uint8_t crc_extra) {
  if (!uart_ready_ || !serial_) return false;
  uint8_t frame[10 + 255 + 2];
  frame[0] = kMavlinkV2Stx;
  frame[1] = payload_len;
  frame[2] = 0;  // incompat
  frame[3] = 0;  // compat
  frame[4] = seq_++;
  frame[5] = 255;  // GCS sysid
  frame[6] = 190;  // GCS companion / mission planner-like
  frame[7] = static_cast<uint8_t>(msgid & 0xFF);
  frame[8] = static_cast<uint8_t>((msgid >> 8) & 0xFF);
  frame[9] = static_cast<uint8_t>((msgid >> 16) & 0xFF);
  memcpy(frame + 10, payload, payload_len);
  const uint16_t crc = mavlinkCrc(frame + 1, static_cast<size_t>(9) + payload_len, crc_extra);
  frame[10 + payload_len] = static_cast<uint8_t>(crc & 0xFF);
  frame[11 + payload_len] = static_cast<uint8_t>((crc >> 8) & 0xFF);
  const size_t total = static_cast<size_t>(12) + payload_len;
  return serial_->write(frame, total) == total;
}

bool FcMavlinkLink::targetReady(String& error) const {
  if (!status_.connected) {
    error = "fc_not_connected";
    return false;
  }
  return true;
}

bool FcMavlinkLink::sendCommandLong(const uint16_t command, const float p1, const float p2,
                                    const float p3, const float p4, const float p5, const float p6,
                                    const float p7, const uint8_t confirmation) {
  if (!status_.connected) {
    status_.last_error = "fc_not_connected";
    return false;
  }
  uint8_t payload[33] = {};
  writeF32(payload + 0, p1);
  writeF32(payload + 4, p2);
  writeF32(payload + 8, p3);
  writeF32(payload + 12, p4);
  writeF32(payload + 16, p5);
  writeF32(payload + 20, p6);
  writeF32(payload + 24, p7);
  payload[28] = static_cast<uint8_t>(command & 0xFF);
  payload[29] = static_cast<uint8_t>((command >> 8) & 0xFF);
  payload[30] = status_.mav_sysid ? status_.mav_sysid : 1;
  payload[31] = status_.mav_compid ? status_.mav_compid : 1;
  payload[32] = confirmation;
  last_ack_ = FcCommandAck{};
  return writeFrame(kMsgCommandLong, payload, 33, kCrcCommandLong);
}

bool FcMavlinkLink::sendDoSetServo(const uint8_t servo_instance, const uint16_t pwm) {
  return sendCommandLong(kMavCmdDoSetServo, static_cast<float>(servo_instance),
                         static_cast<float>(pwm), 0, 0, 0, 0, 0);
}

bool FcMavlinkLink::sendDoMotorTest(const uint8_t motor_instance, const uint8_t throttle_percent,
                                    const float timeout_s) {
  return sendCommandLong(kMavCmdDoMotorTest, static_cast<float>(motor_instance), 0.0f,
                         static_cast<float>(throttle_percent), timeout_s, 0, 0, 0);
}

bool FcMavlinkLink::sendManualControl(const int16_t x, const int16_t y, const uint16_t z,
                                      const int16_t r, const uint16_t buttons) {
  if (!status_.connected) {
    status_.last_error = "fc_not_connected";
    return false;
  }
  uint8_t payload[11] = {};
  payload[0] = status_.mav_sysid ? status_.mav_sysid : 1;
  writeI16(payload + 1, x);
  writeI16(payload + 3, y);
  writeU16le(payload + 5, z);
  writeI16(payload + 7, r);
  writeU16le(payload + 9, buttons);
  return writeFrame(kMsgManualControl, payload, 11, kCrcManualControl);
}

bool FcMavlinkLink::setMessageInterval(const uint32_t msgid, const int32_t interval_us) {
  return sendCommandLong(kMavCmdSetMessageInterval, static_cast<float>(msgid),
                         static_cast<float>(interval_us), 0, 0, 0, 0, 0);
}

bool FcMavlinkLink::requestParamList(String& error) {
  if (!targetReady(error)) return false;
  param_count_ = 0;
  fc_param_seen_ = 0;
  fc_param_total_ = 0;
  params_fetch_active_ = true;
  params_fetch_start_ms_ = millis();
  uint8_t payload[2] = {};
  payload[0] = status_.mav_sysid ? status_.mav_sysid : 1;
  payload[1] = status_.mav_compid ? status_.mav_compid : 1;
  if (!writeFrame(kMsgParamRequestList, payload, 2, kCrcParamRequestList)) {
    error = "param_request_list_failed";
    params_fetch_active_ = false;
    return false;
  }
  if (log_) log_->info("fc", "param_request_list");
  return true;
}

bool FcMavlinkLink::requestParamByName(const char* id, String& error) {
  if (!targetReady(error)) return false;
  if (!id || !id[0] || strlen(id) > 16) {
    error = "bad_param_id";
    return false;
  }
  uint8_t payload[20] = {};
  payload[0] = status_.mav_sysid ? status_.mav_sysid : 1;
  payload[1] = status_.mav_compid ? status_.mav_compid : 1;
  writeI16(payload + 2, -1);
  memcpy(payload + 4, id, strlen(id));
  if (!writeFrame(kMsgParamRequestRead, payload, 20, kCrcParamRequestRead)) {
    error = "param_request_read_failed";
    return false;
  }
  return true;
}

bool FcMavlinkLink::setParam(const char* id, const float value, const int type, String& error) {
  if (!targetReady(error)) return false;
  if (!id || !id[0] || strlen(id) > 16) {
    error = "bad_param_id";
    return false;
  }
  // Write path: only safe_config whitelist (M18 guarded). Read/store may still keep broader set.
  if (!ardu_safety::isWhitelistedSafeConfig(id) ||
      ardu_safety::classifyParam(id) != ardu_safety::SafetyClass::SafeConfig) {
    error = "safety_class_blocked";
    return false;
  }
  uint8_t payload[23] = {};
  writeF32(payload + 0, value);
  memcpy(payload + 4, id, strlen(id));
  payload[20] = type > 0 ? static_cast<uint8_t>(type) : 9;
  payload[21] = status_.mav_sysid ? status_.mav_sysid : 1;
  payload[22] = status_.mav_compid ? status_.mav_compid : 1;
  if (!writeFrame(kMsgParamSet, payload, 23, kCrcParamSet)) {
    error = "param_set_failed";
    return false;
  }
  upsertParam(id, value, payload[20], 0);
  if (log_) log_->info("fc", "param_set_guarded");
  return true;
}

bool FcMavlinkLink::saveParams(String& error) {
  if (!targetReady(error)) return false;
  // MAV_CMD_PREFLIGHT_STORAGE: param1=1 write params to flash
  if (!sendCommandLong(kMavCmdPreflightStorage, 1.0f, 0, 0, 0, 0, 0, 0)) {
    error = status_.last_error.length() ? status_.last_error : "save_failed";
    return false;
  }
  if (log_) log_->info("fc", "param_save_requested");
  return true;
}

bool FcMavlinkLink::startArduStreams(String& error) {
  if (!targetReady(error)) return false;
  // Prefer MESSAGE_INTERVAL; also kick classic data streams for older stacks.
  setMessageInterval(kMsgRcChannels, 100000);       // 10 Hz
  setMessageInterval(kMsgServoOutputRaw, 100000);  // 10 Hz

  auto sendStream = [&](uint8_t stream_id, uint16_t rate_hz) {
    uint8_t payload[6] = {};
    payload[0] = status_.mav_sysid ? status_.mav_sysid : 1;
    payload[1] = status_.mav_compid ? status_.mav_compid : 1;
    writeU16le(payload + 2, rate_hz);
    payload[4] = stream_id;
    payload[5] = 1;  // start
    writeFrame(kMsgRequestDataStream, payload, 6, kCrcRequestDataStream);
  };
  sendStream(kStreamAll, 4);
  sendStream(kStreamExtendedStatus, 4);
  sendStream(kStreamRcChannels, 10);
  sendStream(kStreamExtra1, 4);
  if (log_) log_->info("fc", "ardu_streams_requested");
  return true;
}

void FcMavlinkLink::getArduStatusJson(JsonDocument& doc) const {
  doc["ok"] = true;
  doc["fc_connected"] = status_.connected;
  doc["armed"] = status_.armed;
  doc["params_fetch_active"] = params_fetch_active_;
  doc["params_stored"] = param_count_;
  doc["params_fc_total"] = fc_param_total_;
  doc["params_fc_seen"] = fc_param_seen_;
  doc["params_capacity"] = kMaxStoredParams;
  const unsigned long now = millis();
  doc["rc_age_ms"] = live_.rc_ms ? (now - live_.rc_ms) : 0;
  doc["servo_age_ms"] = live_.servo_ms ? (now - live_.servo_ms) : 0;
  doc["rc_rssi"] = live_.rc_rssi;
  doc["rc_count"] = live_.rc_count;
  JsonArray rc = doc["rc"].to<JsonArray>();
  for (int i = 0; i < 18; ++i) rc.add(live_.rc[i]);
  JsonArray servo = doc["servo"].to<JsonArray>();
  for (int i = 0; i < 16; ++i) servo.add(live_.servo[i]);
  doc["servo_port"] = live_.servo_port;
  doc["last_error"] = status_.last_error;
  doc["last_status_text"] = status_.last_status_text;
  doc["scope"] = "ARMING,FRAME,RC1-16,RCMAP,RC,SERIAL0-6,SERIAL,SERVO1-16,SERVO";
}

void FcMavlinkLink::getArduParamsJson(JsonDocument& doc, const char* group) const {
  doc["ok"] = true;
  doc["group"] = group && group[0] ? group : "all";
  doc["fetch_active"] = params_fetch_active_;
  doc["stored"] = param_count_;
  doc["fc_total"] = fc_param_total_;
  JsonArray arr = doc["params"].to<JsonArray>();
  for (uint16_t i = 0; i < param_count_; ++i) {
    if (!paramMatchesGroup(params_[i].id, group)) continue;
    JsonObject o = arr.add<JsonObject>();
    o["id"] = params_[i].id;
    o["value"] = params_[i].value;
    o["type"] = params_[i].type;
    o["index"] = params_[i].index;
  }
  doc["count"] = arr.size();
}

void FcMavlinkLink::processByte(const uint8_t b, const unsigned long now_ms) {
  if (rx_len_ >= sizeof(rx_buf_)) {
    rx_len_ = 0;
    ++status_.dropped_frames;
  }
  rx_buf_[rx_len_++] = b;

  if (rx_len_ < 2) return;
  if (rx_buf_[0] != kMavlinkV2Stx) {
    memmove(rx_buf_, rx_buf_ + 1, rx_len_ - 1);
    --rx_len_;
    ++status_.parse_errors;
    return;
  }

  const uint8_t payload_len = rx_buf_[1];
  const size_t frame_len = static_cast<size_t>(10) + payload_len + 2;
  if (rx_len_ < frame_len) return;

  const uint8_t incompat = rx_buf_[2];
  if (incompat & 0x01) {
    rx_len_ = 0;
    ++status_.dropped_frames;
    return;
  }

  const uint32_t msgid =
      static_cast<uint32_t>(rx_buf_[7]) | (static_cast<uint32_t>(rx_buf_[8]) << 8) |
      (static_cast<uint32_t>(rx_buf_[9]) << 16);
  const uint8_t sysid = rx_buf_[5];
  const uint8_t compid = rx_buf_[6];
  const uint8_t* payload = rx_buf_ + 10;
  const uint16_t rx_crc = static_cast<uint16_t>(rx_buf_[10 + payload_len]) |
                          (static_cast<uint16_t>(rx_buf_[11 + payload_len]) << 8);

  const uint8_t crc_extra = crcExtraForMsg(msgid);
  if (crc_extra == 0) {
    // Skip unknown message frames without killing the stream.
    memmove(rx_buf_, rx_buf_ + frame_len, rx_len_ - frame_len);
    rx_len_ -= frame_len;
    return;
  }

  const uint16_t calc = mavlinkCrc(rx_buf_ + 1, static_cast<size_t>(9) + payload_len, crc_extra);
  if (calc != rx_crc) {
    ++status_.parse_errors;
    memmove(rx_buf_, rx_buf_ + 1, rx_len_ - 1);
    --rx_len_;
    return;
  }

  handleFrame(payload, payload_len, msgid, sysid, compid, now_ms);
  memmove(rx_buf_, rx_buf_ + frame_len, rx_len_ - frame_len);
  rx_len_ -= frame_len;
}

void FcMavlinkLink::update(const unsigned long now_ms) {
  if (!kFcMavlinkEnabled || !uart_ready_ || !serial_) {
    updateConnection(now_ms);
    return;
  }

  while (serial_->available() > 0) {
    const int b = serial_->read();
    if (b < 0) break;
    ++status_.rx_bytes;
    processByte(static_cast<uint8_t>(b), now_ms);
  }

  updateConnection(now_ms);
}

void FcMavlinkLink::toJson(JsonDocument& doc) const {
  doc["enabled"] = status_.enabled;
  doc["transport"] = "uart";
  doc["protocol"] = "mavlink2";
  doc["uart_num"] = status_.uart_num;
  doc["tx_pin"] = status_.tx_pin;
  doc["rx_pin"] = status_.rx_pin;
  doc["baud"] = status_.baud;
  doc["connected"] = status_.connected;
  doc["heartbeat_age_ms"] = status_.heartbeat_age_ms;
  doc["rx_count"] = status_.rx_count;
  doc["rx_bytes"] = status_.rx_bytes;
  doc["parse_errors"] = status_.parse_errors;
  doc["dropped_frames"] = status_.dropped_frames;
  doc["mav_sysid"] = status_.mav_sysid;
  doc["mav_compid"] = status_.mav_compid;
  doc["autopilot"] = status_.autopilot;
  doc["vehicle_type"] = status_.vehicle_type;
  doc["armed"] = status_.armed;
  doc["base_mode"] = status_.base_mode;
  doc["custom_mode"] = status_.custom_mode;
  doc["system_status"] = status_.system_status;
  if (status_.battery_voltage_v > 0.0f) doc["battery_voltage_v"] = status_.battery_voltage_v;
  if (status_.battery_current_a != 0.0f) doc["battery_current_a"] = status_.battery_current_a;
  if (status_.battery_remaining_pct >= 0) doc["battery_remaining_pct"] = status_.battery_remaining_pct;
  doc["gps_fix_type"] = status_.gps_fix_type;
  doc["gps_sats"] = status_.gps_sats;
  doc["last_status_text"] = status_.last_status_text;
  doc["last_error"] = status_.last_error;
  doc["read_only"] = false;
  doc["command_tx_enabled"] = true;
  doc["command_tx_scope"] = "bench_actuator_and_ardu_params";
  doc["ardu_params_stored"] = param_count_;
  doc["ardu_params_fetch_active"] = params_fetch_active_;
}
