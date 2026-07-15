#pragma once

#include <ArduinoJson.h>

#include "hardware_config.h"
#include "ack_manager.h"
#include "button_manager.h"
#include "display_manager.h"
#include "event_log.h"
#include "link_history.h"
#include "lora_json_link.h"
#include "lora_queue.h"
#include "message_dedupe.h"
#include "operation_mode.h"
#include "persistent_bind.h"
#include "protocol_state.h"
#include "pult_input_manager.h"
#include "status_indicators.h"
#include "usb_host_event_log.h"
#include "gateway_router.h"
#include "usb_serial_nsu_uplink.h"
#include "link_manager.h"
#include "nsu_ping_correlator.h"
#include "link_lora_heltec.h"
#include "link_stub_driver.h"

class WebServerManager;

struct FleetEntry {
  String vehicle_id;
  String node_id;
  unsigned long last_seen_ms = 0;
  int rssi_last = 0;
  float snr_last = 0.0f;
  uint32_t heartbeat_count = 0;
  uint32_t packets_lost = 0;
  uint32_t last_seq = 0;
  bool has_seq = false;
  int link_health_score = 0;
};

struct RangeTestState {
  bool running = false;
  uint32_t sent = 0;
  uint32_t received = 0;
  uint32_t lost = 0;
  float delivery_percent = 0.0f;
  int last_rssi = 0;
  float last_snr = 0.0f;
  int best_rssi = -999;
  int worst_rssi = 0;
  float best_snr = -99.0f;
  float worst_snr = 99.0f;
  unsigned long started_ms = 0;
  uint32_t seq = 0;
};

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
  bool clearSafeMode();
  bool isSafeMode() const { return safe_mode_; }

  EventLog& logger() { return logger_; }
  LoraJsonLink& lora() { return lora_; }
  StatusIndicators& indicators() { return indicators_; }
  ProtocolState& protocol() { return protocol_; }
  DisplayManager& display() { return display_; }
  OperationModeManager& modeManager() { return mode_; }
  PultInputManager& pultInput() { return pult_; }

  void getSystemStatusJson(JsonDocument& doc) const;
  void getFleetJson(JsonDocument& doc) const;
  void getProtocolJson(JsonDocument& doc) const;
  void getBindJson(JsonDocument& doc) const;
  void getManualControlJson(JsonDocument& doc) const;
  void getDiagJson(JsonDocument& doc) const;
  void getModeJson(JsonDocument& doc) const;
  void getControlRoutingJson(JsonDocument& doc) const;
  void getLinkHistoryJson(JsonDocument& doc) const;
  void getRangeTestJson(JsonDocument& doc) const;
  void getPultStatusJson(JsonDocument& doc) const;
  void getPultInputStatusJson(JsonDocument& doc) const;
  void resetPultReportCount();
  void getUsbHostStatusJson(JsonDocument& doc) const;
  void resetUsbHostStats();
  void getDirectSingleJson(JsonDocument& doc) const;

  bool setOperationMode(const char* mode_name, String& error_out);
  bool selectVehicle(const String& vehicle_id, String& error_out);
  bool selectPultDriver(const char* driver, String& error_out);
  const char* pultDriverLastError(const char* driver) const;
  bool setPultVirtualInput(int throttle, int steering, int aux1, int aux2);
  void getPultHidMappingJson(JsonDocument& doc) const;
  bool setPultHidMapping(const JsonObject& obj, String& error_out);
  void resetPultHidMapping();
  void calibratePultHidNeutral();
  bool enableDirectSingleControl(bool confirmed, String& error_out);
  void disableDirectSingleControl();
  bool directSingleStop(String& error_out);
  bool sendProtocolPing(String& error_out);
  bool sendRawTest(String& error_out);
  void resetProtocolStats();
  bool bindVehicle(const String& vehicle_id, String& error_out);
  void unbind();
  bool clearLocalBind(String& error_out);
  BindState bindRuntimeState() const { return bind_runtime_state_; }
  bool enableManualControl(String& error_out);
  void disableManualControl();
  bool sendManualControl(int throttle, int steering, String& error_out);
  bool sendStopControl(const char* reason, String& error_out);

  /** Local browser/BT gamepad failover while NSU station is disconnected. */
  bool localJoystickFailoverAllowed() const;
  void getLocalJoystickStatusJson(JsonDocument& doc) const;
  bool sendLocalJoystickControl(int throttle, int steering, bool deadman, String& error_out);
  bool stopLocalJoystickControl(const char* reason, String& error_out);
  bool startRangeTest(String& error_out);
  void stopRangeTest();
  void resetRangeTest();

  void getNsuUplinkStatusJson(JsonDocument& doc) const;
  void resetNsuUplinkStats();
  bool sendNsuTestLine();
  bool gatewayEnqueueFromRouter(JsonDocument& doc, const char* type_hint, String& error_out);
  void handleNsuSerialLine(JsonDocument& doc);
  void forwardLoraToNsu(JsonDocument& doc, const char* type, int rssi, float snr);
  void sendNsuReject(const char* type, const char* ack_mid, const char* reason, bool ok,
                     const char* rejected_type = nullptr);

  void getLinksJson(JsonDocument& doc) const;
  bool setLinkPolicy(const JsonObjectConst& body, JsonDocument& out, String& err);
  bool setLinkConfig(const JsonObjectConst& body, JsonDocument& out, String& err);
  void getLinkManagerHistoryJson(const String& link_name, JsonDocument& doc) const;
  void resetLinkStats(const String& link_name);
  LinkManager& linkManager() { return link_manager_; }

 private:
  EventLog logger_;
  DisplayManager display_;
  StatusIndicators indicators_;
  ButtonManager button_;
  LoraJsonLink lora_;
  ProtocolState protocol_;
  OperationModeManager mode_;
  PultInputManager pult_;
  LoraTxQueue tx_queue_;
  AckManager ack_;
  MessageDedupe dedupe_;
  LinkHistory link_history_;
  RangeTestState range_test_;
  WebServerManager* web_ = nullptr;

  bool ap_active_ = false;
  bool safe_mode_ = false;
  bool nsu_connected_ = false;
  bool nsu_connected_prev_ = false;
  bool local_joystick_session_ = false;
  unsigned long last_local_joystick_ms_ = 0;
  bool fleet_online_ = false;
  bool bound_ = false;
  bool persisted_bind_ = false;
  BindState bind_runtime_state_ = BindState::UNBOUND;
  bool manual_enabled_ = false;
  bool failsafe_vehicle_lost_ = false;
  unsigned long ap_started_ms_ = 0;
  unsigned long ap_auto_stop_timeout_ms_ = kApAutoStopDefaultMs;
  unsigned long boot_ms_ = 0;
  unsigned long last_manual_send_ms_ = 0;
  unsigned long last_lora_tx_ms_ = 0;
  unsigned long last_history_ms_ = 0;
  unsigned long bound_at_ms_ = 0;
  unsigned long last_bind_hb_ms_ = 0;
  unsigned long bind_request_ms_ = 0;
  uint32_t bind_epoch_ = 0;
  String bind_token_;
  String bind_token_ref_;
  String bind_last_error_;
  TxBindStorage tx_bind_storage_;
  TxPersistentBindRecord tx_bind_record_;
  uint8_t display_page_ = 0;
  String vehicle_id_;
  String node_id_;
  String transmitter_id_ = kDefaultTransmitterId;
  String fleet_id_ = kDefaultFleetId;
  String selected_vehicle_id_;
  String bound_vehicle_id_;
  String bound_node_id_;
  String last_stop_reason_;
  String stop_ack_status_ = "none";
  String last_manual_control_block_reason_;
  bool pult_was_connected_ = false;
  int manual_throttle_ = 0;
  int manual_steering_ = 0;
  uint32_t manual_sent_count_ = 0;
  uint32_t manual_dropped_count_ = 0;
  uint32_t manual_control_blocked_count_ = 0;
  uint32_t stop_sent_count_ = 0;
  uint32_t tx_seq_ = 0;
  FleetEntry fleet_[kFleetMaxVehicles];
  int fleet_count_ = 0;

  GatewayRouter gateway_router_;
  UsbSerialNsuUplink nsu_uplink_;
  LinkManager link_manager_;
  LinkLoraHeltecDriver lora_link_driver_;
  String nsu_preferred_link_;
  NsuPingCorrelator nsu_ping_correlator_;
  unsigned long last_nsu_usb_heartbeat_ms_ = 0;
  uint32_t nsu_hello_seq_ = 0;
  unsigned long last_nsu_route_ok_ms_ = 0;

  ModeSwitchContext buildModeContext() const;
  BindState computeBindState() const;
  void loadPersistentBind();
  bool savePersistentBind(const char* last_error = "");
  void applyPersistedBindToRuntime();
  void updateBindFromVehicleHeartbeat(const String& vid, const String& nid, JsonObjectConst hb);
  bool sendBindRequest(const String& vehicle_id, String& error_out);
  bool sendUnbindRequest(String& error_out);
  void handleBindAck(JsonDocument& doc);
  void handleUnbindAck(JsonDocument& doc);
  bool isBindActive() const;
  bool waitForBindAck(const unsigned long timeout_ms, String& error_out);
  ControlOwner computeControlOwner() const;
  bool bindRequirementMet() const;
  bool gatewayEnabled() const;
  bool directSingleEnabled() const;
  bool nsuControlAllowed() const;
  bool directPultControlAllowed() const;
  bool manualControlAllowed() const;
  String currentBlockReason() const;
  void refreshModeBlockReason();
  void syncDerivedFlags();
  void processDirectSingleAutoSend();
  bool sendManualControlInternal(int throttle, int steering, String& error_out, bool from_pult);
  void processLocalJoystickFailoverWatchdog();
  bool sendLocalJoystickMc_(int throttle, int steering, bool deadman, String& error_out);

  String buildApSsid() const;
  MsgPriority priorityForType(const char* type) const;
  bool requiresAckForType(const char* type) const;
  bool enqueueJson(JsonDocument& doc, const char* type_hint, MsgPriority priority, bool requires_ack);
  bool transmitNow(const String& line, const char* type_hint, MsgPriority priority, bool requires_ack,
                   const String& mid);
  void processTxQueue();
  void processAckTimeouts();
  void sendTxHeartbeat();
  void sendRangePacket();
  void onLoraLine(const String& line, int rssi, float snr);
  void handleIncomingJson(JsonDocument& doc, int rssi, float snr);
  void sendAck(const char* ack_mid, bool ok, const char* from_id);
  void updateFailsafe();
  void updateLinkHistorySample();
  void updateIndicators();
  void updateDisplay();
  void applyGatewayNsuSideEffects();
  void initNsuGateway();
  void initLinkManager();
  void announceNsuGatewayBoot();
  void processNsuUsbHeartbeat();
  void processNsuPendingPingTimeouts();
  void processNsuPingRetries();
  bool handleNsuPongFromLora(JsonDocument& doc, int rssi, float snr);
  void emitNsuPingDiagnostic(const char* stage, const char* nsu_mid, const char* vehicle_id,
                              const char* link, const char* radio_mid = nullptr);
  bool registerNsuPendingPingFromLora(const JsonDocument& lora_doc, const String& link_name,
                                      const String& lora_line);
  void noteLoraPingTransmitted(const String& line, const char* type_hint);
  void fillGatewayHelloPayload(JsonObject p) const;
  void fillTxHeartbeatPayload(JsonObject p) const;
  void sendGatewayHello(const char* ack_mid, bool unsolicited);
  void sendGatewayStatus(bool unsolicited);
  void sendNsuTxHeartbeat(const char* ack_mid, bool unsolicited);
  bool handleNsuContractMessage(const JsonDocument& msg);
  static bool loraLinkSendThunk(void* ctx, const String& line, const char* type_hint, String& err);
  void applyDirectSingleSideEffects();
  FleetEntry* findFleetEntry(const String& vehicle_id);
  const FleetEntry* findFleetEntry(const String& vehicle_id) const;
  FleetEntry* upsertFleetEntry(const String& vehicle_id, const String& node_id);
  bool isVehicleOnline(const String& vehicle_id) const;
  int countOnlineFleet() const;
  void updateFleetHealth(FleetEntry& entry);
  String manualControlBlockReason() const;
  String controlTargetVehicleId() const;
  void appendControlDiagnostics(JsonDocument& doc) const;
};
