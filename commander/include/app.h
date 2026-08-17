#pragma once

#include <ArduinoJson.h>

#include "cmd_usb_monitor.h"
#include "fc_mavlink_link.h"
#include "gps_uart_link.h"
#include "navbus_link.h"
#include "vesc_telemetry_uart_link.h"
#include "bench_actuator_test.h"
#include "pico2_sensor_link.h"
#include "hardware_config.h"
#include "m19_loopback.h"
#include "tlm_ratio.h"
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
#include "passport_config.h"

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
  LinkPresenceState transmitterLinkState() const;

  EventLog& logger() { return logger_; }
  LoraJsonLink& lora() { return lora_; }
  StatusIndicators& indicators() { return indicators_; }
  ProtocolState& protocol() { return protocol_; }
  DisplayManager& display() { return display_; }

  void getSystemStatusJson(JsonDocument& doc) const;
  void getPassportJson(JsonDocument& doc) const;
  void getPassportConfigJson(JsonDocument& doc) const;
  bool setPassportConfigFromJson(JsonDocument& body, String& error);
  void getRadioJson(JsonDocument& doc) const;
  void getProtocolJson(JsonDocument& doc) const;
  void getManualControlJson(JsonDocument& doc) const;
  void getBindJson(JsonDocument& doc) const;
  void getIdentityJson(JsonDocument& doc) const;
  void getDiagJson(JsonDocument& doc) const;
  void getBlocksDiagJson(JsonDocument& doc) const;
  void getLinkHistoryJson(JsonDocument& doc) const;
  void getFcStatusJson(JsonDocument& doc) const;
  void getGpsStatusJson(JsonDocument& doc) const;
  void getNavStatusJson(JsonDocument& doc) const;
  bool setTlmRatioFromJson(JsonDocument& body, String& error);
  TlmRatioId tlmRatioId() const { return tlm_ratio_id_; }
  uint8_t tlmRatioDenom() const {
    return tlmRatioDenomFor(tlm_ratio_id_, kM19LoopbackEnabled);
  }
  void getVescStatusJson(JsonDocument& doc) const;
  void getBenchStatusJson(JsonDocument& doc) const;
  void getControlInventoryJson(JsonDocument& doc) const;
  void getControlStatusJson(JsonDocument& doc) const;
  void getArduStatusJson(JsonDocument& doc) const;
  void getArduParamsJson(JsonDocument& doc, const char* group) const;
  bool arduFetchParams(String& error);
  bool arduRequestParam(const char* id, String& error);
  bool arduSetParam(const char* id, float value, int type, String& error);
  bool arduSetParamGuarded(const char* id, float value, int type, bool bench_mode,
                           bool operator_confirmed, const char* safety_class, String& error,
                           float* readback_out = nullptr);
  bool arduSaveParams(const char* confirm, String& error);
  bool arduStartStreams(String& error);
  bool arduApplyRadioCalibration(JsonDocument& body, String& error);
  bool arduSetServoPwm(uint8_t servo, uint16_t pwm, const char* confirm, String& error);
  void resetFcStats();
  void resetNavStats();
  void resetVescStats();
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
  VescTelemetryUartLink vesc_;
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
  uint8_t tx_missed_heartbeats_ = 0;
  unsigned long last_expected_tx_hb_ms_ = 0;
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

  CmdPassportConfigStorage passport_config_storage_;
  CmdPassportConfig passport_config_{};
  bool passport_config_loaded_ = false;
  unsigned long last_auto_passport_ms_ = 0;
  unsigned long last_nav_snapshot_ms_ = 0;
  unsigned long last_nav_compact_ms_ = 0;
  unsigned long last_fc_snapshot_ms_ = 0;
  unsigned long last_vesc_snap_ms_ = 0;
  unsigned long last_peri_snapshot_ms_ = 0;
  unsigned long last_vehicle_status_ms_ = 0;
  unsigned long last_snap_debug_ms_ = 0;
  bool last_nav_detect_ok_ = false;
  bool last_fc_detect_ok_ = false;
  bool last_fc_hb_seen_ = false;
  int last_vesc_fault_sent_ = 0;
  bool last_vesc_config_session_sent_ = false;
  bool next_nav_compact_is_imu_ = false;
  TlmRatioId tlm_ratio_id_ = TlmRatioId::Std;
  uint32_t tlm_link_nonce_ = 0;
  uint32_t tlm_compact_slot_count_ = 0;
  uint32_t tlm_slots_offered_ = 0;
  uint32_t tlm_slots_skipped_off_ = 0;
  unsigned long last_tlm_slot_ms_ = 0;
  uint32_t nav_gps_tx_count_ = 0;
  uint32_t nav_imu_tx_count_ = 0;
  uint32_t nav_full_tx_count_ = 0;
  uint32_t nav_tx_fail_count_ = 0;
  size_t nav_gps_last_bytes_ = 0;
  size_t nav_imu_last_bytes_ = 0;
  size_t nav_full_last_bytes_ = 0;
  char last_nav_out_type_[8] = "";
  uint32_t last_nav_out_seq_ = 0;
  unsigned long last_nav_out_ms_ = 0;
  size_t last_nav_out_payload_bytes_ = 0;
  bool last_nav_out_has_lat_lon_ = false;
  bool last_nav_out_has_imu_ = false;
  double last_nav_out_lat_ = 0.0;
  double last_nav_out_lon_ = 0.0;
  char last_nav_out_drop_reason_[48] = "";
  void noteNavOutSuccess(const char* type, size_t bytes, uint32_t seq, bool has_lat_lon,
                         bool has_imu, double lat, double lon);
  void noteNavOutDrop(const char* type, size_t bytes, const char* reason);
  static constexpr unsigned long kAutoPassportMinIntervalMs = 5000;
  // REALDATA: keep under LoRa MTU (220B) — compact frames only.
  // Compact/heavy unsolicited TLM is gated by ELRS-style tlm_ratio (see tlm_ratio.h).
  static constexpr unsigned long kNavFullFallbackIntervalMs = 30000;
  static constexpr unsigned long kFcSnapshotIntervalMs = 1000;
  static constexpr unsigned long kVescSnapshotIntervalMs = 1000;
  static constexpr unsigned long kPeriSnapshotIntervalMs = 5000;
  static constexpr unsigned long kVehicleStatusIntervalMs = 1000;
  static constexpr unsigned long kSnapDebugIntervalMs = 1000;
  static constexpr unsigned long kM19RxQuietMs = 700;
  static constexpr unsigned long kM19EchoTxGuardMs = 300;
  static constexpr unsigned long kM19SnapshotMuteAfterRxMs = 500;
  // Secondary (fc/peri/vt/full) only on rich ratios and every N compact slots.
  static constexpr uint32_t kTlmSecondaryEveryCompactSlots = 8;

  bool m19ShouldDeferUnsolicitedTx() const;
  bool m19SnapshotMutedForLoopback() const;
  bool m19TryListenBeforeTalk(bool is_echo);
  void m19SetQuietMode(bool active, uint8_t level = kM19QuietFull);
  bool m19BinaryAirActive() const { return kM19PingBinaryAir || binary_air_runtime_; }
  void m19SetBinaryAirRuntime(bool on) { binary_air_runtime_ = on; }
  void processPendingLoopbackEcho();
  void loadVehicleIdentity();
  bool saveVehicleIdentity(const char* last_error = "");
  bool isIdentityAssigned() const;
  const char* effectiveSrcId() const;
  bool messageTargetsThisDevice(JsonDocument& doc) const;
  void fillPassportPayload(JsonObject p, int rssi, float snr) const;
  void fillPeripheralsDiscovery(JsonObject peripherals) const;
  void sendPassportSnapshot(const char* ack_mid, int rssi = 0, float snr = 0.0f);
  void sendNavigationGpsCompact();
  void sendNavigationImuCompact();
  void sendNavigationSnapshot(const char* ack_mid = nullptr);
  void sendFlightControllerSnapshot(const char* ack_mid = nullptr);
  void sendVescTelemetrySnapshot(const char* ack_mid = nullptr);
  void sendPeripheralsSnapshot(const char* ack_mid = nullptr);
  void maybeSendRuntimeSnapshots();
  void maybeLogHardwareDetect();
  void loadTlmRatio();
  bool saveTlmRatio();
  bool consumeTelemetrySlot(unsigned long now_ms);
  const char* navReasonCode(const GpsUartStatus& gps, const FcMavlinkStatus& fc) const;
  const char* fcReasonCode(const FcMavlinkStatus& fc) const;
  void sendDeviceIdentityUnknown();
  void sendVehicleIdentityAck(const char* ack_mid, bool ok, const char* reason);
  void sendVehicleStatus(const char* ack_mid, int rssi = 0, float snr = 0.0f);
  void sendControlBlockInventory(const char* ack_mid);
  void sendControlStatusSnapshot(const char* ack_mid);
  void handleLoopbackPing(JsonDocument& doc, int rssi, float snr);
  void handleLoopbackIntentEcho(JsonDocument& doc, int rssi, float snr);
  void handleLoopbackNeutralEcho(JsonDocument& doc, int rssi, float snr);
  void handleLimitedBenchOutput(JsonDocument& doc, int rssi, float snr);
  bool sendLoopbackEchoOrReject(JsonDocument& out, const char* type_hint, const char* ack_mid,
                               int32_t seq, const char* vehicle_hint);
  void handleRequestPassport(JsonDocument& doc, int rssi, float snr);
  void handleProvisionVehicleIdentity(JsonDocument& doc);
  void maybeSendIdentityUnknown();
  void maybeAutoSendPassport();
  void loadPassportConfig();

  uint32_t loopback_rx_count_ = 0;
  uint32_t loopback_echo_sent_count_ = 0;
  uint32_t loopback_echo_immediate_count_ = 0;
  uint32_t loopback_reject_count_ = 0;
  uint32_t ping_rx_count_ = 0;
  uint32_t pong_sent_count_ = 0;
  uint32_t status_rx_count_ = 0;
  uint32_t radio_tx_echo_count_ = 0;
  uint32_t radio_tx_fail_count_ = 0;
  uint32_t echo_tx_fail_count_ = 0;
  uint32_t p0_echo_sent_count_ = 0;
  uint32_t snapshot_muted_for_loopback_count_ = 0;
  uint32_t loopback_echo_delay_sum_ms_ = 0;
  uint32_t loopback_echo_delay_samples_ = 0;
  uint32_t loopback_echo_delay_ms_min_ = 0;
  uint32_t loopback_echo_delay_ms_max_ = 0;
  int32_t last_loopback_seq_ = 0;
  String last_loopback_reason_;
  String last_trace_id_;
  unsigned long last_loopback_echo_ms_ = 0;
  unsigned long last_loopback_rx_ms_ = 0;
  unsigned long loopback_rx_started_ms_ = 0;
  bool quiet_mode_active_ = false;
  uint8_t quiet_mode_level_ = kM19QuietOff;
  bool binary_air_runtime_ = false;
  String rf_profile_id_ = kM19RfProfileMedium;
  bool limited_bench_active_ = false;
  float limited_bench_steering_pct_ = 0.0f;
  bool soft_lbt_active_ = false;
  bool cad_hardware_active_ = true;
  unsigned long lbt_backoff_until_ms_ = 0;
  unsigned long pending_echo_due_ms_ = 0;
  bool pending_echo_active_ = false;
  String pending_echo_line_;
  String pending_echo_type_;
  int32_t pending_echo_seq_ = 0;
  uint32_t soft_lbt_defer_count_ = 0;
  uint32_t echo_reply_delay_count_ = 0;
  uint32_t echo_reply_sent_count_ = 0;
  uint32_t echo_retry_duplicate_rx_count_ = 0;
  uint32_t quiet_mode_enter_count_ = 0;
  uint32_t quiet_mode_exit_count_ = 0;
  uint32_t veh_hb_deferred_quiet_count_ = 0;
  uint32_t snapshot_muted_quiet_count_ = 0;
  uint32_t status_deferred_quiet_count_ = 0;
  uint32_t cmd_echo_sent_clear_busy_count_ = 0;
  uint32_t cmd_snapshot_mute_expired_count_ = 0;
  int32_t last_echoed_seq_ = -1;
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
