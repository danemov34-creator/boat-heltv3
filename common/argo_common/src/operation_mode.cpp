#include "operation_mode.h"

const char* operationModeToString(const OperationMode mode) {
  switch (mode) {
    case OperationMode::GATEWAY_NSU:
      return "GATEWAY_NSU";
    case OperationMode::DIRECT_SINGLE:
      return "DIRECT_SINGLE";
  }
  return "GATEWAY_NSU";
}

const char* operationModeLabel(const OperationMode mode) {
  switch (mode) {
    case OperationMode::GATEWAY_NSU:
      return "Шлюз НСУ";
    case OperationMode::DIRECT_SINGLE:
      return "Пульт одиночный";
  }
  return "Шлюз НСУ";
}

OperationMode operationModeFromString(const char* s) {
  if (!s) return OperationMode::GATEWAY_NSU;
  if (strcasecmp(s, "GATEWAY_NSU") == 0 || strcasecmp(s, "GATEWAY") == 0 ||
      strcasecmp(s, "gateway") == 0)
    return OperationMode::GATEWAY_NSU;
  if (strcasecmp(s, "DIRECT_SINGLE") == 0 || strcasecmp(s, "SINGLE") == 0 ||
      strcasecmp(s, "single") == 0)
    return OperationMode::DIRECT_SINGLE;
  return OperationMode::GATEWAY_NSU;
}

const char* controlOwnerToString(const ControlOwner owner) {
  switch (owner) {
    case ControlOwner::NONE:
      return "NONE";
    case ControlOwner::NSU_ARGO:
      return "NSU_ARGO";
    case ControlOwner::LOCAL_PULT:
      return "LOCAL_PULT";
  }
  return "NONE";
}

ControlOwner controlOwnerFromString(const char* s) {
  if (!s) return ControlOwner::NONE;
  if (strcasecmp(s, "NSU_ARGO") == 0 || strcasecmp(s, "NSU") == 0) return ControlOwner::NSU_ARGO;
  if (strcasecmp(s, "LOCAL_PULT") == 0 || strcasecmp(s, "PULT") == 0)
    return ControlOwner::LOCAL_PULT;
  return ControlOwner::NONE;
}

const char* bindStateToString(const BindState state) {
  switch (state) {
    case BindState::UNBOUND:
      return "UNBOUND";
    case BindState::DISCOVERED:
      return "DISCOVERED";
    case BindState::BIND_REQUESTED:
      return "BIND_REQUESTED";
    case BindState::BOUND:
      return "BOUND";
    case BindState::RESTORED_BOUND:
      return "RESTORED_BOUND";
    case BindState::STALE:
      return "STALE";
    case BindState::LOST:
      return "LOST";
    case BindState::FAILED:
      return "FAILED";
  }
  return "UNBOUND";
}

void OperationModeManager::setOperationMode(const OperationMode mode) {
  operation_mode_ = mode;
  last_change_ms_ = millis();
  last_error_ = "";
}

void OperationModeManager::setBlockReason(const char* reason) {
  block_reason_ = reason ? reason : "";
}

bool OperationModeManager::trySetGatewayNsu(const ModeSwitchContext& ctx, String& error_out) {
  block_reason_ = "";
  last_error_ = "";

  if (ctx.safe_mode) {
    error_out = "safe_mode";
    block_reason_ = "safe_mode";
    last_error_ = error_out;
    return false;
  }

  setOperationMode(OperationMode::GATEWAY_NSU);
  block_reason_ = "";
  return true;
}

bool OperationModeManager::trySetDirectSingle(const ModeSwitchContext& ctx, String& error_out) {
  block_reason_ = "";
  last_error_ = "";

  if (ctx.safe_mode) {
    error_out = "safe_mode";
    block_reason_ = "safe_mode";
    last_error_ = error_out;
    return false;
  }

  if (!ctx.selected_vehicle_id || ctx.selected_vehicle_id[0] == '\0') {
    error_out = "no_selected_vehicle";
    block_reason_ = "no_selected_vehicle";
    last_error_ = error_out;
    return false;
  }

  setOperationMode(OperationMode::DIRECT_SINGLE);

  if (!ctx.selected_vehicle_online) {
    block_reason_ = "selected_vehicle_offline";
  } else if (!ctx.bound) {
    block_reason_ = "bind_required";
  } else if (!ctx.pult_connected) {
    block_reason_ = "pult_not_connected";
  } else if (ctx.range_test_active) {
    block_reason_ = "range_test_active";
  } else {
    block_reason_ = "";
  }

  return true;
}
