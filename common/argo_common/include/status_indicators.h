#pragma once

#include <ArduinoJson.h>

class DisplayManager;

enum class IndicatorState {
  kBooting,
  kRunning,
  kApEnabled,
  kLinkOk,
  kLinkError,
  kSafeMode,
};

class StatusIndicators {
 public:
  void begin(DisplayManager* display, int system_led_pin, int link_led_pin, bool use_external_leds,
             bool led_active_high);
  void setState(IndicatorState state, bool on);
  void updateBlink(unsigned long now_ms);
  void getStatusJson(JsonDocument& doc) const;

 private:
  DisplayManager* display_ = nullptr;
  int system_led_pin_ = -1;
  int link_led_pin_ = -1;
  bool use_external_leds_ = false;
  bool active_high_ = true;
  bool system_on_ = false;
  bool link_on_ = false;
  bool blink_phase_ = false;
  unsigned long last_blink_ms_ = 0;
  IndicatorState system_state_ = IndicatorState::kBooting;
  IndicatorState link_state_ = IndicatorState::kLinkError;

  void writeLed(int pin, bool on) const;
};
