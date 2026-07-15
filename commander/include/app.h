#pragma once

#include <ArduinoJson.h>

#include "cmd_usb_monitor.h"
#include "fc_mavlink_link.h"
#include "gps_uart_link.h"
#include "navbus_link.h"
#include "bench_actuator_test.h"
#include "pico2_sensor_link.h"
#include "hardware_config.h"
#include "button_manager.h"
#include "display_manager.h"
#include "event_log.h"
#include "link_history.h"
#include "lora_json_link.h"
#include "message_dedupe.h"
#include "persistent_bind.h"
#include "protocol_state.h"
#include "status_indicators.h"
#include "vehicle_identity.h"

class WebServerManager;

class App {
 public:
  void init();
  void update();

  bool startAccessPoint();
  void stopAccessPoint();
  bool isAccessPointActive() const { return ap_active_; }
  unsigned long getAccessPointUptimeMs() const;
  unsigned long getAccessPointAutoStopTimeoutMs() const { return ap_auto_stop_timeout_ms_; }
  unsigned long getAccessPointAutoStopRemainingMs() const;
  void setAccessPointAutoStopTimeoutMs(unsigned long timeout_ms);
  void cycleDisplayPage();

  void activateSafeMode();
  bool isSafeMode() const { return safe_mode_; }
  bool isTransmitterConnected() const;

  EventLog& logger() { return logger_; }
  LoraJsonLink& lora() { return lora_; }
  StatusIndicators& indicators() { return indicators_; }
  ProtocolState& protocol() { return protocol_; }
  DisplayManager& display() { return display_; }

  void getSystemStatusJson(JsonDocument& doc) const;
  void getPassportJson(JsonDocument& doc) const;
  void getRadioJson(JsonDocument& doc) const;
  void getProtocolJson(JsonDocument& doc) const;
  void getManualControlJson(JsonDocument& doc) const;
  void getBindJson(JsonDocument& doc) const;
  void getIdentityJson(JsonDocument& doc) const;
  void getDiagJson(JsonDocument& doc) const;
  void getLinkHistoryJson(JsonDocument& doc) const;
  void getFcStatusJson(JsonDocument& doc) const;
  void getGpsStatusJson(JsonDocument& doc) const;
  void getNavStatusJson(JsonDocument& doc) const;
  void getBenchStatusJson(JsonDocument& doc) const;
  void getControlInventoryJson(JsonDocument& doc) const;
  void getControlStatusJson(JsonDocument& doc) const;
  void getArduStatusJson(JsonDocument& doc) const;
  void getArduParamsJson(JsonDocument& doc, const char* group) const;
  bool arduFetchParams(String& error);
  bool arduRequestParam(const char* id, String& error);
  bool arduSetParam(const char* id, float value, int type, String& error);
  bool arduSaveParams(const char* confirm, String& error);
  bool arduStartStreams(String& error);
  bool arduApplyRadioCalibration(JsonDocument& body, String& error);
  bool arduSetServoPwm(uint8_t servo, uint16_t pwm, const char* confirm, String& error);
  void resetFcStats();
  void resetNavStats();
  bool benchRudderTest(uint8_t servo, uint16_t pwm, uint32_t duration_ms, const char* confirm,
                       String& error);
  bool benchMotorTest(uint8_t motor, uint8_t throttle_percent, uint32_t duration_ms,
                      const char* confirm, String& error);
  bool benchKill(String& error);

  void printPicoStatus() const;
  void printAggregateSensorStatus() const;

  bool sendRawTest(String& error_out);
  void resetProtocolStats();
  void sendTestHeartbeat();
  void unbindLocal();

 private:
  EventLog logger_;
  DisplayManager display_;
  StatusIndicators indicators_;
  ButtonManager button_;
  LoraJsonLink lora_;
  ProtocolState protocol_;
  MessageDedupe dedupe_;
  LinkHistory link_history_;
  FcMavlinkLink fc_mavlink_;
  GpsUartLink gps_uart_;
  Pico2SensorLink pico2_sensor_;
  NavBusLink navbus_;
  BenchActuatorTest bench_;
  CmdUsbMonitor usb_monitor_;
  WebServerManager* web_ = nullptr;

  bool ap_active_ = false;
  bool safe_mode_ = false;
  bool control_timeout_ = false;
  bool tx_lost_failsafe_ = false;
  unsigned long ap_started_ms_ = 0;
  unsigned long ap_auto_stop_timeout_ms_ = kApAutoStopDefaultMs;
  unsigned long boot_ms_ = 0;
  uint8_t display_page_ = 0;
  unsigned long last_tx_rx_ms_ = 0;
  unsigned long last_control_ms_ = 0;
  unsigned long last_history_ms_ = 0;
  uint32_t cmd_seq_ = 0;
  uint32_t manual_control_count_ = 0;
  uint32_t range_rx_count_ = 0;
  uint32_t cmd_stop_rx_count_ = 0;
  bool manual_control_enabled_ = false;
  int last_throttle_ = 0;
  int last_steering_ = 0;
  String last_mode_ = "manual";
  String last_stop_reason_;
  String vehicle_id_;
  String node_id_;
  String vehicle_name_ = "Boat Alpha";
  String last_tx_id_;

  CmdIdentityStorage identity_storage_;
  CmdIdentityRecord identity_record_{};
  bool identity_loaded_ = false;
  unsigned long last_identity_unknown_ms_ = 0;
  static constexpr unsigned long kIdentityUnknownIntervalMs = 30000;

  void loadVehicleIdentity();
  bool saveVehicleIdentity(const char* last_error = "");
  bool isIdentityAssigned() const;
  const char* effectiveSrcId() const;
  bool messageTargetsThisDevice(JsonDocument& doc) const;
  void fillPassportPayload(JsonObject p, int rssi, float snr) const;
  void sendPassportSnapshot(const char* ack_mid, int rssi = 0, float snr = 0.0f);
  void sendDeviceIdentityUnknown();
  void sendVehicleIdentityAck(const char* ack_mid, bool ok, const char* reason);
  void sendVehicleStatus(const char* ack_mid, int rssi = 0, float snr = 0.0f);
  void sendControlBlockInventory(const char* ack_mid);
  void sendControlStatusSnapshot(const char* ack_mid);
  void handleRequestPassport(JsonDocument& doc, int rssi, float snr);
  void handleProvisionVehicleIdentity(JsonDocument& doc);
  void maybeSendIdentityUnknown();

  bool cmd_bound_ = false;
  bool persisted_bind_ = false;
  uint32_t bind_epoch_ = 0;
  unsigned long bound_since_ms_ = 0;
  String bound_tx_id_;
  String bind_token_;
  String bind_token_ref_;
  String bind_last_error_;
  CmdBindStorage cmd_bind_storage_;
  CmdPersistentBindRecord cmd_bind_record_;

  void loadPersistentBind();
  bool savePersistentBind(const char* last_error = "");
  void sendBindAck(const char* ack_mid, bool ok, const char* reason, const char* token = nullptr);
  void sendUnbindAck(const char* ack_mid, bool ok, const char* reason = "");
  void handleBindRequest(JsonDocument& doc);
  void handleUnbindRequest(JsonDocument& doc);
  bool validateUnbindToken(const char* tref) const;

  String buildApSsid() const;
  bool sendJsonLine(JsonDocument& doc, const char* type_hint, bool requires_ack = false);
  void sendAck(const char* ack_mid, bool ok);
  void sendPong(const char* reply_to, const char* nsu_mid = nullptr, int rssi = 0, float snr = 0.0f);
  void sendRangeAck(const char* ack_mid, uint32_t seq, int rssi, float snr);
  void onLoraLine(const String& line, int rssi, float snr);
  void sendVehicleHeartbeat();
  void updateIndicators();
  void updateDisplay();
  void updateControlTimeout();
  void updateFailsafe();
  void updateLinkHistorySample();
  void handleIncomingJson(JsonDocument& doc, int rssi, float snr);
  void applyLoraMcToFc_(const JsonDocument& doc);
};
