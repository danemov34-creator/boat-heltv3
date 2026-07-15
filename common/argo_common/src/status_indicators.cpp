#include "status_indicators.h"

void StatusIndicators::begin(DisplayManager* display, const int system_led_pin,
                              const int link_led_pin, const bool use_external_leds,
                              const bool led_active_high) {
  display_ = display;
  system_led_pin_ = system_led_pin;
  link_led_pin_ = link_led_pin;
  use_external_leds_ = use_external_leds;
  active_high_ = led_active_high;
  if (use_external_leds_) {
    if (system_led_pin_ >= 0) {
      pinMode(system_led_pin_, OUTPUT);
      writeLed(system_led_pin_, false);
    }
    if (link_led_pin_ >= 0) {
      pinMode(link_led_pin_, OUTPUT);
      writeLed(link_led_pin_, false);
    }
  }
}

void StatusIndicators::writeLed(const int pin, const bool on) const {
  if (pin < 0) return;
  const int level = active_high_ ? (on ? HIGH : LOW) : (on ? LOW : HIGH);
  digitalWrite(pin, level);
}

void StatusIndicators::setState(const IndicatorState state, const bool on) {
  if (state == IndicatorState::kBooting || state == IndicatorState::kRunning ||
      state == IndicatorState::kApEnabled || state == IndicatorState::kSafeMode) {
    system_state_ = state;
    system_on_ = on;
    if (use_external_leds_) writeLed(system_led_pin_, on);
    return;
  }
  link_state_ = state;
  link_on_ = on;
  if (use_external_leds_ && state != IndicatorState::kLinkError) {
    writeLed(link_led_pin_, on);
  }
}

void StatusIndicators::updateBlink(const unsigned long now_ms) {
  if (!use_external_leds_) return;
  if (link_state_ != IndicatorState::kLinkError || !link_on_) return;
  if (now_ms - last_blink_ms_ < 400) return;
  last_blink_ms_ = now_ms;
  blink_phase_ = !blink_phase_;
  writeLed(link_led_pin_, blink_phase_);
}

void StatusIndicators::getStatusJson(JsonDocument& doc) const {
  doc["display"] = "oled";
  doc["external_leds_enabled"] = use_external_leds_;
  doc["system_led_pin"] = system_led_pin_;
  doc["link_led_pin"] = link_led_pin_;
  doc["system_on"] = system_on_;
  doc["link_on"] = link_on_;
  doc["system_state"] = static_cast<int>(system_state_);
  doc["link_state"] = static_cast<int>(link_state_);
}
