#pragma once

#include <ArduinoJson.h>

#include "protocol_constants.h"

struct ModeSwitchContext {
  bool safe_mode = false;
  bool range_test_active = false;
  bool bound = false;
  bool pult_connected = false;
  bool selected_vehicle_online = false;
  bool manual_control_enabled = false;
  const char* selected_vehicle_id = "";
};

class OperationModeManager {
 public:
  OperationMode operationMode() const { return operation_mode_; }
  const String& blockReason() const { return block_reason_; }
  const String& lastError() const { return last_error_; }
  unsigned long lastChangeMs() const { return last_change_ms_; }

  bool trySetGatewayNsu(const ModeSwitchContext& ctx, String& error_out);
  bool trySetDirectSingle(const ModeSwitchContext& ctx, String& error_out);

  void setOperationMode(OperationMode mode);
  void setBlockReason(const char* reason);

 private:
  OperationMode operation_mode_ = OperationMode::GATEWAY_NSU;
  String block_reason_;
  String last_error_;
  unsigned long last_change_ms_ = 0;
};
