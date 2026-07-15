#pragma once

#include <Arduino.h>

constexpr size_t kMaxLoraPacketBytes = 220;
constexpr size_t kWarnLoraPacketBytes = 180;

constexpr unsigned long kControlTimeoutMs = 1500;
constexpr unsigned long kManualControlTimeoutMs = 1500;
constexpr unsigned long kTxLostTimeoutMs = 3000;
constexpr unsigned long kHeartbeatTimeoutMs = 3000;
constexpr unsigned long kPingTimeoutMs = 5000;
constexpr unsigned long kLinkHealthOkMs = 2000;
constexpr unsigned long kLinkHealthDegradeMs = 5000;
constexpr unsigned long kLinkHealthDeadMs = 10000;
constexpr unsigned long kManualControlMinIntervalMs = 200;
constexpr unsigned long kMinLoraTxIntervalMs = 120;
constexpr unsigned long kAckTimeoutMs = 800;
constexpr unsigned long kRangeTestIntervalMs = 1000;
constexpr unsigned long kTxHeartbeatIntervalMs = 1000;
constexpr unsigned long kVehicleHeartbeatIntervalMs = 1000;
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
