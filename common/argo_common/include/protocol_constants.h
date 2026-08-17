#pragma once

#include <Arduino.h>

constexpr size_t kMaxLoraPacketBytes = 220;
constexpr size_t kWarnLoraPacketBytes = 180;

constexpr unsigned long kControlTimeoutMs = 1500;
constexpr unsigned long kManualControlTimeoutMs = 1500;
// M18.LORA.LINK.STABILITY.1 — hysteresis (avoid binary flap on one missed hb).
// ONLINE while age <= online_ttl; STALE until stale_ttl; OFFLINE after offline_ttl
// and/or N missed heartbeats. Failsafe uses offline only.
constexpr unsigned long kLinkOnlineTtlMs = 3000;
constexpr unsigned long kLinkStaleTtlMs = 10000;
constexpr unsigned long kLinkOfflineTtlMs = 15000;
constexpr uint8_t kMissedHeartbeatsForOffline = 3;
constexpr unsigned long kTxLostTimeoutMs = kLinkOfflineTtlMs;       // was 3000 — binary flap
constexpr unsigned long kHeartbeatTimeoutMs = kLinkOfflineTtlMs;    // vehicle / fleet presence
constexpr unsigned long kPingTimeoutMs = 5000;
constexpr unsigned long kLinkHealthOkMs = 2000;
constexpr unsigned long kLinkHealthDegradeMs = 5000;
constexpr unsigned long kLinkHealthDeadMs = 10000;

enum class LinkPresenceState : uint8_t { UNKNOWN = 0, ONLINE, STALE, OFFLINE };

inline LinkPresenceState computeLinkPresence(const unsigned long last_seen_ms,
                                             const unsigned long now_ms,
                                             const uint8_t missed_heartbeats = 0) {
  if (last_seen_ms == 0) return LinkPresenceState::UNKNOWN;
  const unsigned long age = now_ms - last_seen_ms;
  if (age <= kLinkOnlineTtlMs) return LinkPresenceState::ONLINE;
  if (age <= kLinkStaleTtlMs) return LinkPresenceState::STALE;
  if (age <= kLinkOfflineTtlMs && missed_heartbeats < kMissedHeartbeatsForOffline) {
    return LinkPresenceState::STALE;
  }
  return LinkPresenceState::OFFLINE;
}

inline const char* linkPresenceToString(const LinkPresenceState state) {
  switch (state) {
    case LinkPresenceState::ONLINE:
      return "online";
    case LinkPresenceState::STALE:
      return "stale";
    case LinkPresenceState::OFFLINE:
      return "offline";
    default:
      return "unknown";
  }
}

inline bool linkPresenceIsConnected(const LinkPresenceState state) {
  return state == LinkPresenceState::ONLINE || state == LinkPresenceState::STALE;
}
constexpr unsigned long kManualControlMinIntervalMs = 200;
constexpr unsigned long kMinLoraTxIntervalMs = 120;
constexpr unsigned long kAckTimeoutMs = 800;
constexpr unsigned long kRangeTestIntervalMs = 1000;
constexpr unsigned long kTxHeartbeatIntervalMs = 1000;
constexpr unsigned long kVehicleHeartbeatIntervalMs = 1000;
// M19 diagnostic reverse keepalive: TX must leave airtime for the 1 Hz
// Commander heartbeat and NAV. This remains below the 5 s stale deadline.
constexpr unsigned long kM19TxDiagnosticKeepaliveMs = 3000;
constexpr unsigned long kStatusIntervalMs = 3000;

constexpr uint8_t kMaxAckRetries = 3;
constexpr uint8_t kDedupeCacheSize = 16;
constexpr uint8_t kLinkHistorySize = 60;
constexpr uint8_t kLoraQueueCapacity = 24;

constexpr int kFleetMaxVehicles = 8;

enum class MsgPriority : uint8_t {
  PRIORITY_CRITICAL = 0,
  PRIORITY_HIGH = 1,
  PRIORITY_NORMAL = 2,
  PRIORITY_LOW = 3
};

enum class OperationMode : uint8_t { GATEWAY_NSU = 0, DIRECT_SINGLE };

enum class ControlOwner : uint8_t { NONE = 0, NSU_ARGO, LOCAL_PULT };

enum class BindState : uint8_t {
  UNBOUND = 0,
  DISCOVERED,
  BIND_REQUESTED,
  BOUND,
  RESTORED_BOUND,
  STALE,
  LOST,
  FAILED
};

const char* operationModeToString(OperationMode mode);
const char* operationModeLabel(OperationMode mode);
OperationMode operationModeFromString(const char* s);

const char* controlOwnerToString(ControlOwner owner);
ControlOwner controlOwnerFromString(const char* s);

const char* bindStateToString(BindState state);
