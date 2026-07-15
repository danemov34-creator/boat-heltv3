#pragma once

#include <ArduinoJson.h>

#include "fc_mavlink_link.h"
#include "bench_actuator_test.h"
#include "protocol_state.h"

// Read-only control inventory / status for ARGO M19 prep. No actuator side effects.
void fillControlBlockInventoryPayload(JsonObject p, const char* vehicle_id, const char* hardware_uid,
                                      const FcMavlinkLink& fc);
void fillControlBlockInventoryCompact(JsonObject p, const char* vehicle_id, const char* hardware_uid,
                                      const FcMavlinkLink& fc);
void fillControlStatusSnapshotPayload(JsonObject p, const char* vehicle_id, const char* hardware_uid,
                                      const FcMavlinkLink& fc, const BenchActuatorTest& bench,
                                      const ProtocolState& protocol, bool tx_lost_failsafe,
                                      bool mock_only, unsigned long last_control_ms, unsigned long now_ms);
