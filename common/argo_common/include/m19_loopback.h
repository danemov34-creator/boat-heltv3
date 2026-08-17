#pragma once

// M19.0 SAFE loopback only — diagnostic echo path.
// NEVER drives motor / ESC / servo / PWM / RC / arm / disarm.
//
// Compile with -DM19_LOOPBACK_ENABLED=true on TX Gateway + Commander bench envs.
// Physical actuator paths remain independently disabled / forbidden.

#ifndef M19_LOOPBACK_ENABLED
#define M19_LOOPBACK_ENABLED false
#endif

constexpr bool kM19LoopbackEnabled = (M19_LOOPBACK_ENABLED);

// NSU USB message types (JSON Lines envelope t=...)
static constexpr char kNsuControlLoopbackPing[] = "control_loopback_ping";
static constexpr char kNsuControlLoopbackPong[] = "control_loopback_pong";
static constexpr char kNsuControlLoopbackIntentEcho[] = "control_loopback_intent_echo";
static constexpr char kNsuControlNeutralEcho[] = "control_neutral_echo";
static constexpr char kNsuControlLoopbackSoakBegin[] = "control_loopback_soak_begin";
static constexpr char kNsuControlLoopbackSoakEnd[] = "control_loopback_soak_end";

// M19.1 limited physical bench (typed only — never raw motor/servo/PWM/RC).
static constexpr char kNsuBenchOutputEnable[] = "bench_output_enable";
static constexpr char kNsuBenchOutputDisable[] = "bench_output_disable";
static constexpr char kNsuBenchNeutral[] = "bench_neutral";
static constexpr char kNsuBenchSteeringTest[] = "bench_steering_test";
static constexpr char kNsuBenchOutputStatus[] = "bench_output_status";
static constexpr char kNsuBenchOutputAck[] = "bench_output_ack";
static constexpr bool kM19LimitedPhysicalBenchEnabled = true;
static constexpr float kM19BenchMaxSteeringPercent = 10.0f;
static constexpr float kM19BenchMaxThrottlePercent = 0.0f;

// Compact LoRa types (keep under kMaxLoraPacketBytes)
static constexpr char kLoraLoopbackPing[] = "lb_ping";
static constexpr char kLoraLoopbackPong[] = "lb_pong";
static constexpr char kLoraLoopbackIntent[] = "lb_intent";
static constexpr char kLoraLoopbackIntentAck[] = "lb_iecho";
static constexpr char kLoraLoopbackNeutral[] = "lb_neut";
static constexpr char kLoraLoopbackNeutralAck[] = "lb_necho";
static constexpr char kLoraSoakBegin[] = "lb_sqb";
static constexpr char kLoraSoakEnd[] = "lb_sqe";

static constexpr char kM19LoopbackUiBanner[] =
    "M19 loopback active / physical output disabled";

// M19 R3 half-duplex / CAD-LBT defaults
static constexpr bool kM19ListenBeforeTalk = true;
static constexpr bool kM19CadEnabled = true;
static constexpr unsigned long kM19CadTimeoutMs = 80;
static constexpr unsigned long kM19BusyBackoffMinMs = 40;
static constexpr unsigned long kM19BusyBackoffMaxMs = 180;
static constexpr uint8_t kM19MaxTxAttempts = 3;
static constexpr unsigned long kM19EchoRxWindowMs = 900;
static constexpr unsigned long kM19PostEchoGuardMs = 150;
static constexpr unsigned long kM19EchoReplyDelayMs = 80;
static constexpr unsigned long kM19EchoReplyJitterMs = 30;
static constexpr unsigned long kM19VehHbDuringSoakMs = 5000;
static constexpr unsigned long kM19SoftLbtRecentRxMs = 60;

// M19 R4/R5 ping_only @2Hz readiness (ping_wait)
static constexpr unsigned long kM19PingEchoRxWindowMs = 1800;
static constexpr unsigned long kM19PingPostEchoGuardMs = 180;
static constexpr unsigned long kM19PingCommanderReplyDelayMs = 90;
static constexpr unsigned long kM19PingCommanderReplyJitterMs = 20;
static constexpr unsigned long kM19PingLateEchoAcceptWindowMs = 2500;
static constexpr unsigned long kM19PingRetryTimeoutMs = 1400;
static constexpr unsigned long kM19PingFinalTimeoutMs = 2200;
static constexpr bool kM19PingUltraCompact = true;
// R7: compile default OFF — enable at runtime via soak_begin binary_air=true after parser/handshake OK.
static constexpr bool kM19PingBinaryAir = false;
static constexpr uint8_t kM19BinaryPingVersion = 1;
static constexpr size_t kM19PingBinaryBytes = 12;
// quiet_mode: 0=off, 1=light, 2=full, 3=minimal (R6 ping readiness default)
static constexpr uint8_t kM19QuietOff = 0;
static constexpr uint8_t kM19QuietLight = 1;
static constexpr uint8_t kM19QuietFull = 2;
static constexpr uint8_t kM19QuietMinimal = 3;
// CAD policy: 0=full, 1=background_only, 2=reply_slot_skip, 3=off_for_probe_only
static constexpr uint8_t kM19CadPolicyFull = 0;
static constexpr uint8_t kM19CadPolicyBackgroundOnly = 1;
static constexpr uint8_t kM19CadPolicyReplySlotSkip = 2;
static constexpr uint8_t kM19CadPolicyOffProbeOnly = 3;
// R6 ping reply slot (Commander)
static constexpr unsigned long kM19PingReplyDelayFastMs = 60;
static constexpr unsigned long kM19PingReplyJitterFastMs = 10;
// Radio profile ids (string match on soak_begin)
static constexpr char kM19RfProfileCurrent[] = "current_long_range";
static constexpr char kM19RfProfileMedium[] = "bench_medium";
static constexpr char kM19RfProfileFast[] = "bench_fast_short_range";
static constexpr char kM19RfProfileFastBw250[] = "bench_fast_bw250";
static constexpr char kM19RfProfilePingReady[] = "bench_ping_readiness";
static constexpr char kNsuGetRadioProfile[] = "get_radio_profile";
static constexpr char kNsuRadioProfileReport[] = "radio_profile_report";
static constexpr char kNsuGetM19AirCapabilities[] = "get_m19_air_capabilities";
static constexpr char kNsuM19AirCapabilities[] = "m19_air_capabilities";
// LoRa: TX→CMD profile/capability query + CMD→TX reply (BW250 proof)
static constexpr char kLoraRadioProfileQuery[] = "lb_rfpq";
static constexpr char kLoraRadioProfileReply[] = "lb_rfpr";
static constexpr char kLoraAirCapQuery[] = "lb_capq";
static constexpr char kLoraAirCapReply[] = "lb_capr";

