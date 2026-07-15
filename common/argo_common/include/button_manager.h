#pragma once

#include <Arduino.h>
#include <functional>
class ButtonManager {
 public:
  using VoidCallback = std::function<void()>;

  void begin(int primary_pin, int external_pin = -1);
  void update();

  void onShortPress(VoidCallback callback);
  void onLongPress(VoidCallback callback);
  void onVeryLongPress(VoidCallback callback);

  void setTiming(unsigned long debounce_ms, unsigned long long_ms, unsigned long safe_ms);

  /** True while user button is held (after debounce). */
  bool isPressed() const { return pressed_; }
  unsigned long pressDurationMs() const {
    return pressed_ ? millis() - press_start_ms_ : 0;
  }

 private:
  int primary_pin_ = -1;
  int external_pin_ = -1;
  bool last_reading_ = false;
  bool pressed_ = false;
  bool long_fired_ = false;
  bool safe_fired_ = false;
  unsigned long last_change_ms_ = 0;
  unsigned long press_start_ms_ = 0;
  unsigned long debounce_ms_ = 50;
  unsigned long long_ms_ = 5000;
  unsigned long safe_ms_ = 10000;

  VoidCallback short_cb_;
  VoidCallback long_cb_;
  VoidCallback very_long_cb_;

  bool isPressedRaw() const;
};
