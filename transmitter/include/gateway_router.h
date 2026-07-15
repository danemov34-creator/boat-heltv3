#pragma once

#include <ArduinoJson.h>

#include <functional>

struct GatewayRouterStats {
  uint32_t rejected_control_count = 0;
  uint32_t routed_to_lora_count = 0;
  uint32_t forwarded_from_lora_count = 0;
  String last_route_error;
};

class GatewayRouter {
 public:
  using EnqueueLoraFn = std::function<bool(JsonDocument&, const char*, String&)>;
  using RangeStartFn = std::function<bool(String&)>;
  using RangeStopFn = std::function<void()>;
  using RangeResetFn = std::function<void()>;
  using LogFn = std::function<void(const char*, const char*)>;

  struct Hooks {
    EnqueueLoraFn enqueue_lora;
    RangeStartFn start_range_test;
    RangeStopFn stop_range_test;
    RangeResetFn reset_range_test;
    LogFn log_warn;
    LogFn log_info;
  };

  struct Config {
    const char* tx_id = "TX-001";
    String selected_vehicle_id;
    bool enabled = true;
  };

  void setHooks(const Hooks& hooks) { hooks_ = hooks; }
  void setConfig(const Config& config) { config_ = config; }
  const GatewayRouterStats& stats() const { return stats_; }
  void resetStats();

  void noteForwardedFromLora();

  bool normalizeNsuMessage(const JsonDocument& in, JsonDocument& out, String& error) const;
  bool isForbiddenControlType(const char* type) const;
  bool isAllowedNsuType(const char* type) const;
  bool shouldForwardLoraType(const char* type) const;

  bool routeNsuToLora(const JsonDocument& nsu_msg, String& reason, String& ack_mid);
  bool buildNsuFromLora(const JsonDocument& lora_msg, const char* type, const int rssi,
                          const float snr, JsonDocument& out) const;

 private:
  Hooks hooks_;
  Config config_;
  GatewayRouterStats stats_;

  bool resolveTarget(const char* dst, String& target_out, String& reason) const;
  bool buildLoraFromNsu(const JsonDocument& nsu_msg, JsonDocument& lora_out, String& reason) const;
};
