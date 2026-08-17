#pragma once

#include <Arduino.h>

struct DisplayStatus {
  const char* role = "TX";
  bool link_ok = false;
  int rssi = 0;
  float snr = 0.0f;
  uint32_t tx_count = 0;
  uint32_t rx_count = 0;
  bool ap_active = false;
  uint8_t ap_clients = 0;
  bool safe_mode = false;
  const char* hint = "";
  int fleet_count = 0;
  bool tx_seen = false;
  const char* mode = "GATEWAY_NSU";
  const char* ap_ssid = "";
  const char* ap_ip = "192.168.4.1";
  bool ap_auto_stop_enabled = false;
  unsigned long ap_auto_stop_remaining_ms = 0;
  unsigned long ap_uptime_ms = 0;
  bool ap_screen = false;
  bool safe_screen = false;
  uint8_t oled_page = 0;
  int link_health = 0;
  bool manual_control_enabled = false;
  const char* bound_vehicle = "";
  bool range_test_running = false;
  float range_delivery_percent = 0.0f;
  uint32_t range_lost = 0;
  int mc_throttle = 0;
  int mc_steering = 0;
  bool mc_received = false;
  bool mock_only = true;
  bool pult_connected = false;
  bool nsu_connected = false;
  int peers_live = 0;
  int peers_known = 0;
  const char* connections_zero_reason_short = "";
  const char* last_peer_packet_type = "";
  bool bind_ok = false;
  const char* bind_status = "";
  const char* active_pult_driver = "";
  const char* usb_status = "";
  const char* pult_interface = "";
  uint32_t pult_report_count = 0;
  bool detection_phase_only = true;
  bool pult_ctrl_locked = true;
  bool usb_host_available = false;
  bool vbus_known = false;
  bool vbus_present = false;
  bool pult_feature_frozen = true;
  bool nsu_usb_recent_rx = false;
  bool nsu_usb_error = false;
  bool nsu_route_ok = false;
  const char* active_link_name = "lora_heltec";
  const char* link_policy_mode = "AUTO";
  int active_link_health = 0;
  bool fc_enabled = false;
  bool fc_connected = false;
  bool fc_armed = false;
  float fc_battery_v = 0.0f;
  uint8_t fc_gps_fix = 0;
  uint8_t fc_gps_sats = 0;
  bool nav_enabled = false;
  bool nav_connected = false;
  uint8_t nav_gps_fix = 0;
  bool nav_imu_ok = false;
  const char* bench_active = "OFF";
};

class DisplayManager {
 public:
  bool begin(int sda_pin, int scl_pin, int rst_pin, int vext_pin = -1);
  void showSplash(unsigned long hold_ms = 1800);
  void showStatus(const DisplayStatus& status);
  void showBoot(const char* role, const char* message);
  void setEnabled(bool enabled);
  bool isReady() const { return ready_; }

 private:
  bool enabled_ = false;
  bool ready_ = false;
  int sda_pin_ = -1;
  int scl_pin_ = -1;
  int rst_pin_ = -1;
  unsigned long last_draw_ms_ = 0;
  DisplayStatus cached_;
  void drawIfReady();
};
