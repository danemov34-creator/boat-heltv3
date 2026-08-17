#include "control_inventory.h"

#include "bench_actuator_config.h"
#include "fc_mavlink_config.h"
#include "hardware_config.h"
#include "m19_loopback.h"

#include <string.h>

namespace {

void addChannel(JsonArray channels, const char* id, const char* physical, const char* actuator,
                const char* signal, float min_v, float neu, float max_v, float safe, float dry_min,
                float dry_max, bool inverted, uint32_t timeout_ms, const char* failsafe) {
  JsonObject c = channels.add<JsonObject>();
  c["channel_id"] = id;
  c["physical_output"] = physical;
  c["actuator_type"] = actuator;
  c["signal_type"] = signal;
  c["min_value"] = min_v;
  c["neutral_value"] = neu;
  c["max_value"] = max_v;
  c["safe_value"] = safe;
  c["dry_test_min"] = dry_min;
  c["dry_test_max"] = dry_max;
  c["inverted"] = inverted;
  c["timeout_ms"] = timeout_ms;
  c["failsafe_action"] = failsafe;
}

}  // namespace

void fillControlBlockInventoryPayload(JsonObject p, const char* vehicle_id, const char* hardware_uid,
                                      const FcMavlinkLink& fc) {
  p["schema_version"] = 1;
  p["control_enabled"] = false;
  p["runtime_control_enabled"] = false;
  p["m19_control_enabled"] = false;
  p["m19_loopback_enabled"] = kM19LoopbackEnabled;
  p["physical_output_enabled"] = false;
  p["firmware_name"] = "boat-heltec-cmd";
  p["firmware_version"] = kFirmwareVersion;
  if (vehicle_id && vehicle_id[0]) p["vehicle_id"] = vehicle_id;
  else p["vehicle_id"].set(nullptr);
  p["hardware_uid"] = hardware_uid ? hardware_uid : "";
  p["actuator_owner"] = "ardupilot_speedybee";
  p["command_path"] = "commander_local_bench_mavlink_only";
  p["lora_manual_control"] = "mock_only";
  p["nav_controls_actuators"] = false;
  p["heltec_direct_pwm"] = false;

  JsonObject board = p["commander_board"].to<JsonObject>();
  board["board_name"] = "Heltec WiFi LoRa 32 V3";
  board["role"] = "commander";
  board["also_role"] = "flight_controller_bridge";

  JsonObject fcj = p["flight_controller"].to<JsonObject>();
  fcj["board_name"] = "SpeedyBee F405 V3";
  fcj["role"] = "actuator_controller";
  fcj["connected"] = fc.status().connected;
  fcj["armed"] = fc.status().armed;
  JsonObject uart = fcj["uart"].to<JsonObject>();
  uart["tx_gpio"] = kFcUartTxPin;
  uart["rx_gpio"] = kFcUartRxPin;
  uart["baud"] = kFcUartBaud;
  uart["protocol"] = "mavlink2";

  JsonArray channels = p["control_channels"].to<JsonArray>();
  addChannel(channels, "steering", "mavlink_do_set_servo_default_1", "rudder", "pwm_us",
             kBenchRudderHardMinPwm, kBenchRudderTrimPwm, kBenchRudderHardMaxPwm, kBenchRudderTrimPwm,
             kBenchRudderDefaultMinPwm, kBenchRudderDefaultMaxPwm, false, 300, "neutral");
  addChannel(channels, "throttle", "mavlink_do_motor_test_default_1", "motor", "normalized_percent", 0,
             0, 100, 0, 0, kBenchMotorHardMaxPercent, false, kBenchMotorMaxDurationMs, "stop");
  addChannel(channels, "arm", "mavlink_heartbeat_armed_bit", "command", "boolean", 0, 0, 1, 0, 0, 0,
             false, kFcHeartbeatTimeoutMs, "read_only");
  addChannel(channels, "disarm", "mavlink_heartbeat_armed_bit", "command", "boolean", 0, 1, 1, 1, 0, 0,
             false, kFcHeartbeatTimeoutMs, "read_only");
  addChannel(channels, "stop", "bench_kill_or_mock_stop", "safety", "boolean", 0, 1, 1, 1, 1, 1, false,
             1500, "stop");

  JsonObject arming = p["arming"].to<JsonObject>();
  arming["supported"] = true;
  arming["source"] = "flight_controller";
  arming["read_state_method"] = "mavlink_heartbeat";
  if (!fc.status().connected) arming["armed_state"] = "unknown";
  else arming["armed_state"] = fc.status().armed ? "armed" : "disarmed";
  arming["required_before_motor"] = true;
  arming["required_before_motor_enforced_by_heltec"] = false;
  arming["disarm_on_timeout"] = false;
  arming["disarm_on_link_loss"] = false;
  arming["disarm_on_estop"] = false;
  arming["command_implemented"] = false;

  JsonObject safety = p["safety"].to<JsonObject>();
  safety["control_allowed_default"] = false;
  safety["requires_operator_confirm"] = true;
  safety["requires_passport_assigned"] = true;
  safety["requires_known_vehicle_resume"] = true;
  safety["requires_link_quality_minimum"] = true;
  safety["min_link_health_score"] = 30;
  safety["requires_battery_minimum"] = false;
  safety["watchdog_timeout_ms"] = 300;
  safety["command_timeout_ms"] = 1500;
  safety["estop_available"] = false;
  safety["manual_override_available"] = false;
  JsonArray fot = safety["failsafe_on_timeout"].to<JsonArray>();
  fot.add("neutral_rudder");
  fot.add("stop_motor");
  JsonArray fol = safety["failsafe_on_link_loss"].to<JsonArray>();
  fol.add("stop_motor");
  fol.add("neutral_rudder");

  JsonObject joy = p["joystick_mapping_recommendation"].to<JsonObject>();
  joy["throttle_axis"] = "right_trigger";
  joy["steering_axis"] = "left_stick_x";
  joy["arm_button_combo"] = "Start+A";
  joy["disarm_button_combo"] = "Back+B";
  joy["deadzone"] = 0.08;
  joy["throttle_curve"] = "linear";
  joy["steering_curve"] = "linear";
  joy["require_deadman"] = true;
  joy["suggested_deadman_button"] = "LB";
  joy["preview_only_until_m19"] = true;

  JsonObject tel = p["telemetry_fields"].to<JsonObject>();
  tel["control_block_online"] = "available";
  tel["armed_state"] = "available";
  tel["failsafe_state"] = "partial";
  tel["estop_state"] = "not_available";
  tel["rudder_current_value"] = "not_available";
  tel["throttle_current_value"] = "not_available";
  tel["link_health_score"] = "available";
  tel["battery_voltage"] = "available";
}

void fillControlBlockInventoryCompact(JsonObject p, const char* vehicle_id, const char* hardware_uid,
                                      const FcMavlinkLink& fc) {
  p["schema_version"] = 1;
  p["control_enabled"] = false;
  p["runtime_control_enabled"] = false;
  if (vehicle_id && vehicle_id[0]) p["vehicle_id"] = vehicle_id;
  else p["vehicle_id"].set(nullptr);
  p["hardware_uid"] = hardware_uid ? hardware_uid : "";
  p["fw"] = kFirmwareVersion;
  p["actuator_owner"] = "ardupilot_speedybee";
  p["command_path"] = "bench_mavlink_only";
  p["lora_mc"] = "mock_only";
  p["fc_ok"] = fc.status().connected;
  p["armed"] = fc.status().armed;
  p["tx_gpio"] = kFcUartTxPin;
  p["rx_gpio"] = kFcUartRxPin;
  p["baud"] = kFcUartBaud;
  JsonArray channels = p["control_channels"].to<JsonArray>();
  JsonObject steer = channels.add<JsonObject>();
  steer["channel_id"] = "steering";
  steer["physical_output"] = "mavlink_do_set_servo_default_1";
  steer["actuator_type"] = "rudder";
  steer["signal_type"] = "pwm_us";
  steer["min_value"] = kBenchRudderHardMinPwm;
  steer["neutral_value"] = kBenchRudderTrimPwm;
  steer["max_value"] = kBenchRudderHardMaxPwm;
  steer["safe_value"] = kBenchRudderTrimPwm;
  steer["dry_test_min"] = kBenchRudderDefaultMinPwm;
  steer["dry_test_max"] = kBenchRudderDefaultMaxPwm;
  steer["failsafe_action"] = "neutral";
  JsonObject thr = channels.add<JsonObject>();
  thr["channel_id"] = "throttle";
  thr["physical_output"] = "mavlink_do_motor_test_default_1";
  thr["actuator_type"] = "motor";
  thr["signal_type"] = "normalized_percent";
  thr["min_value"] = 0;
  thr["neutral_value"] = 0;
  thr["max_value"] = 100;
  thr["safe_value"] = 0;
  thr["dry_test_min"] = 0;
  thr["dry_test_max"] = kBenchMotorHardMaxPercent;
  thr["failsafe_action"] = "stop";
  JsonObject arming = p["arming"].to<JsonObject>();
  arming["supported"] = true;
  arming["source"] = "flight_controller";
  arming["command_implemented"] = false;
  if (!fc.status().connected) arming["armed_state"] = "unknown";
  else arming["armed_state"] = fc.status().armed ? "armed" : "disarmed";
  JsonObject safety = p["safety"].to<JsonObject>();
  safety["control_allowed_default"] = false;
  safety["requires_operator_confirm"] = true;
  safety["export_ref"] = "docs/export_for_argo/control_block_inventory.json";
}

void fillControlStatusSnapshotPayload(JsonObject p, const char* vehicle_id, const char* hardware_uid,
                                      const FcMavlinkLink& fc, const BenchActuatorTest& bench,
                                      const ProtocolState& protocol, const bool tx_lost_failsafe,
                                      const bool mock_only, const unsigned long last_control_ms,
                                      const unsigned long now_ms) {
  if (vehicle_id && vehicle_id[0]) p["vehicle_id"] = vehicle_id;
  else p["vehicle_id"].set(nullptr);
  p["hardware_uid"] = hardware_uid ? hardware_uid : "";
  p["control_enabled"] = false;
  p["mock_only"] = mock_only;
  p["m19_loopback_enabled"] = kM19LoopbackEnabled;
  p["physical_output_enabled"] = false;
  p["control_block_online"] = fc.status().connected;
  p["last_control_heartbeat_ms"] = fc.status().heartbeat_age_ms;
  if (!fc.status().connected) p["armed_state"] = "unknown";
  else p["armed_state"] = fc.status().armed ? "armed" : "disarmed";
  p["failsafe_state"] = tx_lost_failsafe ? "tx_lost" : "ok";
  JsonObject estop = p["estop_state"].to<JsonObject>();
  estop["status"] = "not_available";
  JsonObject motor_en = p["motor_enabled"].to<JsonObject>();
  motor_en["status"] = "planned";
  JsonObject rudder_en = p["rudder_enabled"].to<JsonObject>();
  rudder_en["status"] = "planned";
  p["control_owner"] = "NONE";
  p["command_timeout_ms"] = 1500;
  if (last_control_ms > 0) p["last_command_age_ms"] = now_ms - last_control_ms;
  else p["last_command_age_ms"].set(nullptr);
  JsonObject rudder_cur = p["rudder_current_value"].to<JsonObject>();
  rudder_cur["status"] = "not_available";
  JsonObject thr_cur = p["throttle_current_value"].to<JsonObject>();
  thr_cur["status"] = "not_available";
  JsonObject rudder_tgt = p["rudder_target_value"].to<JsonObject>();
  rudder_tgt["status"] = "partial";
  rudder_tgt["source"] = "bench_local_only";
  JsonObject thr_tgt = p["throttle_target_value"].to<JsonObject>();
  thr_tgt["status"] = "partial";
  thr_tgt["source"] = "bench_local_only";
  if (fc.status().battery_voltage_v > 0.0f) p["battery_voltage"] = fc.status().battery_voltage_v;
  else p["battery_voltage"].set(nullptr);
  if (fc.status().battery_current_a != 0.0f) p["battery_current"] = fc.status().battery_current_a;
  else p["battery_current"].set(nullptr);
  p["link_health_score"] = protocol.link_health_score;
  p["bench_active"] = bench.status().active_test;
  p["fc_connected"] = fc.status().connected;
}
