#include "button_manager.h"

#include <Arduino.h>

void ButtonManager::begin(const int primary_pin, const int external_pin) {
  primary_pin_ = primary_pin;
  external_pin_ = external_pin;
  if (primary_pin_ >= 0) pinMode(primary_pin_, INPUT_PULLUP);
  if (external_pin_ >= 0) pinMode(external_pin_, INPUT_PULLUP);
  last_reading_ = isPressedRaw();
  pressed_ = false;
  long_fired_ = false;
  safe_fired_ = false;
}

void ButtonManager::setTiming(const unsigned long debounce_ms, const unsigned long long_ms,
                               const unsigned long safe_ms) {
  debounce_ms_ = debounce_ms;
  long_ms_ = long_ms;
  safe_ms_ = safe_ms;
}

bool ButtonManager::isPressedRaw() const {
  bool pressed = false;
  if (primary_pin_ >= 0 && digitalRead(primary_pin_) == LOW) pressed = true;
  if (external_pin_ >= 0 && digitalRead(external_pin_) == LOW) pressed = true;
  return pressed;
}

void ButtonManager::update() {
  if (primary_pin_ < 0 && external_pin_ < 0) return;
  const bool reading = isPressedRaw();
  const unsigned long now = millis();
  if (reading != last_reading_) {
    last_change_ms_ = now;
    last_reading_ = reading;
  }
  if ((now - last_change_ms_) < debounce_ms_) return;

  if (reading && !pressed_) {
    pressed_ = true;
    press_start_ms_ = now;
    long_fired_ = false;
    safe_fired_ = false;
  }

  if (reading && pressed_) {
    const unsigned long held = now - press_start_ms_;
    if (!safe_fired_ && held >= safe_ms_ && very_long_cb_) {
      safe_fired_ = true;
      long_fired_ = true;
      very_long_cb_();
    } else if (!long_fired_ && held >= long_ms_ && long_cb_) {
      long_fired_ = true;
      long_cb_();
    }
  }

  if (!reading && pressed_) {
    pressed_ = false;
    const unsigned long held = now - press_start_ms_;
    if (!long_fired_ && !safe_fired_ && short_cb_) {
      short_cb_();
    } else if (!long_fired_ && !safe_fired_ && held < long_ms_) {
      // tap shorter than long — short already handled above
    }
    long_fired_ = false;
    safe_fired_ = false;
  }
}

void ButtonManager::onShortPress(const VoidCallback callback) { short_cb_ = callback; }
void ButtonManager::onLongPress(const VoidCallback callback) { long_cb_ = callback; }
void ButtonManager::onVeryLongPress(const VoidCallback callback) { very_long_cb_ = callback; }
