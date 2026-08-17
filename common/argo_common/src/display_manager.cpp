#include "display_manager.h"

#include <Wire.h>
#include <SSD1306Wire.h>

namespace {
SSD1306Wire* g_display = nullptr;

void enableVext(const int vext_pin) {
  if (vext_pin < 0) return;
  pinMode(vext_pin, OUTPUT);
  digitalWrite(vext_pin, LOW);
  delay(100);
}

bool isGatewayMode(const char* mode) {
  return mode && (strcmp(mode, "GATEWAY_NSU") == 0 || strcmp(mode, "GATEWAY") == 0);
}

bool isDirectSingleMode(const char* mode) {
  return mode && (strcmp(mode, "DIRECT_SINGLE") == 0 || strcmp(mode, "SINGLE") == 0);
}

const char* bindOledCompact(const char* st) {
  if (!st || !st[0] || strcmp(st, "UNBOUND") == 0) return "NONE";
  if (strcmp(st, "STALE") == 0 || strcmp(st, "BIND_REQUESTED") == 0 ||
      strcmp(st, "DISCOVERED") == 0)
    return "WAIT";
  if (strcmp(st, "BOUND") == 0 || strcmp(st, "RESTORED_BOUND") == 0) return "OK";
  if (strcmp(st, "LOST") == 0) return "LOST";
  if (strcmp(st, "FAILED") == 0) return "ERR";
  return "???";
}

String formatDurationShort(unsigned long ms) {
  const unsigned long sec = (ms + 999) / 1000;
  const unsigned long min = sec / 60;
  const unsigned long rem_sec = sec % 60;
  if (min > 0) return String(min) + "m " + String(rem_sec) + "s";
  return String(rem_sec) + "s";
}

void drawPageIndicator(const DisplayStatus& st, uint8_t page, uint8_t total = 2) {
  g_display->setTextAlignment(TEXT_ALIGN_RIGHT);
  g_display->drawString(127, 0, String(page + 1) + "/" + String(total));
  g_display->setTextAlignment(TEXT_ALIGN_LEFT);
}

void drawWifiApPage(const DisplayStatus& st) {
  drawPageIndicator(st, 1);
  g_display->drawString(0, 0, "WiFi / Web");
  g_display->drawString(0, 14, st.ap_active ? "AP: ON" : "AP: OFF");
  if (st.ap_active && st.ap_clients > 0) {
    g_display->drawString(72, 14, String("Cl:") + String(st.ap_clients));
  }
  if (st.ap_active && st.ap_ssid && st.ap_ssid[0]) {
    g_display->drawString(0, 28, st.ap_ssid);
  } else if (!st.ap_active) {
    g_display->drawString(0, 28, "Hold 5s: start AP");
  } else if (st.ap_ip && st.ap_ip[0]) {
    g_display->drawString(0, 28, String("IP: ") + st.ap_ip);
  }
  if (st.ap_active) {
    if (!st.ap_auto_stop_enabled) {
      g_display->drawString(0, 42, String("Up: ") + formatDurationShort(st.ap_uptime_ms));
      g_display->drawString(72, 42, "No limit");
    } else {
      g_display->drawString(0, 42,
                            String("Off in: ") + formatDurationShort(st.ap_auto_stop_remaining_ms));
    }
  } else {
    g_display->drawString(0, 42, st.ap_auto_stop_enabled ? "Auto-off: ON" : "Auto-off: OFF");
  }
}
}  // namespace

bool DisplayManager::begin(const int sda_pin, const int scl_pin, const int rst_pin,
                            const int vext_pin) {
  sda_pin_ = sda_pin;
  scl_pin_ = scl_pin;
  rst_pin_ = rst_pin;
  enabled_ = true;
  enableVext(vext_pin);
  if (rst_pin_ >= 0) {
    pinMode(rst_pin_, OUTPUT);
    digitalWrite(rst_pin_, LOW);
    delay(20);
    digitalWrite(rst_pin_, HIGH);
    delay(20);
  }
  Wire.begin(sda_pin_, scl_pin_);
  Wire.setClock(400000);
  g_display = new SSD1306Wire(0x3c, sda_pin_, scl_pin_, GEOMETRY_128_64);
  ready_ = g_display->init();
  if (!ready_) {
    enabled_ = false;
    return false;
  }
  g_display->flipScreenVertically();
  g_display->setFont(ArialMT_Plain_10);
  showSplash();
  return true;
}

void DisplayManager::showSplash(const unsigned long hold_ms) {
  if (!enabled_ || !ready_ || !g_display) return;
  g_display->clear();
  g_display->setFont(ArialMT_Plain_16);
  g_display->setTextAlignment(TEXT_ALIGN_CENTER);
  g_display->drawString(64, 22, "A.R.G.O.");
  g_display->display();
  if (hold_ms > 0) delay(hold_ms);
  g_display->setFont(ArialMT_Plain_10);
  g_display->setTextAlignment(TEXT_ALIGN_LEFT);
}

void DisplayManager::setEnabled(const bool enabled) { enabled_ = enabled; }

void DisplayManager::showBoot(const char* role, const char* message) {
  if (!enabled_) return;
  cached_.role = role ? role : "ARGO";
  cached_.hint = message ? message : "boot";
  drawIfReady();
}

void DisplayManager::showStatus(const DisplayStatus& status) {
  if (!enabled_) return;
  const unsigned long now = millis();
  if ((now - last_draw_ms_) < 250 && !status.safe_screen) return;
  last_draw_ms_ = now;
  cached_ = status;
  drawIfReady();
}

void DisplayManager::drawIfReady() {
  if (!enabled_ || !ready_ || !g_display) return;
  g_display->clear();
  g_display->setTextAlignment(TEXT_ALIGN_LEFT);

  if (cached_.safe_screen || cached_.safe_mode) {
    g_display->setFont(ArialMT_Plain_16);
    g_display->drawString(0, 4, "SAFE MODE");
    g_display->setFont(ArialMT_Plain_10);
    g_display->drawString(0, 28, "CONTROL BLOCKED");
    g_display->drawString(0, 42, cached_.ap_active ? "AP: ON" : "AP: OFF");
    g_display->display();
    return;
  }

  const bool is_cmd = cached_.role && strcmp(cached_.role, "CMD") == 0;

  if (cached_.range_test_running && !is_cmd) {
    g_display->drawString(0, 0, "RANGE TEST");
    g_display->drawString(0, 14, String("RX ") + String(cached_.range_delivery_percent, 0) + "%");
    g_display->drawString(0, 28, String(cached_.rssi) + "dBm " + String(cached_.snr, 1) + "dB");
    g_display->drawString(0, 42, String("LOST:") + String(cached_.range_lost));
    g_display->drawString(72, 42, cached_.ap_active ? "AP:ON" : "AP:OFF");
    g_display->display();
    return;
  }

  if (cached_.hint && cached_.hint[0] && !cached_.link_ok && cached_.tx_count == 0) {
    g_display->drawString(0, 0, String("ARGO ") + cached_.role);
    g_display->drawString(0, 14, cached_.hint);
    g_display->display();
    return;
  }

  if (is_cmd && cached_.oled_page == 0) {
    drawPageIndicator(cached_, 0);
    g_display->drawString(0, 0, "A.R.G.O. CMD");
    if (cached_.nav_enabled) {
      String navLine = cached_.nav_connected ? "NAV:OK" : "NAV:NO";
      navLine += " GPS:";
      navLine += String(cached_.nav_gps_fix);
      navLine += cached_.nav_imu_ok ? " IMU:OK" : " IMU:NO";
      g_display->drawString(0, 14, navLine);
    } else if (cached_.fc_enabled) {
      g_display->drawString(0, 14, cached_.fc_connected ? "FC:OK" : "FC:NO");
      g_display->drawString(72, 14, cached_.fc_armed ? "ARM:YES" : "ARM:NO");
    } else {
      g_display->drawString(0, 14, cached_.mc_received ? "MC: RX" : "MC: NO");
    }
    if (cached_.fc_enabled) {
      g_display->drawString(0, 28, cached_.fc_connected ? "FC:OK" : "FC:NO");
      g_display->drawString(64, 28, cached_.fc_armed ? "ARM:YES" : "ARM:NO");
    } else {
      g_display->drawString(0, 28, String("Thr:") + String(cached_.mc_throttle));
    }
    String bench = "BENCH:";
    bench += (cached_.bench_active && cached_.bench_active[0]) ? cached_.bench_active : "OFF";
    g_display->drawString(0, 42, bench);
    g_display->display();
    return;
  }

  if (is_cmd && cached_.oled_page == 1) {
    drawWifiApPage(cached_);
    g_display->display();
    return;
  }

  if (!is_cmd && (isGatewayMode(cached_.mode) ||
                  (isDirectSingleMode(cached_.mode) && cached_.pult_feature_frozen))) {
    if (cached_.oled_page == 1) {
      drawWifiApPage(cached_);
      g_display->display();
      return;
    }
    drawPageIndicator(cached_, 0);
    g_display->drawString(0, 0, "A.R.G.O. TX");
    String usbPeer = String("USB:") + (cached_.nsu_connected ? "OK" : "NO");
    usbPeer += " Peer:" + String(cached_.peers_live > 0 ? cached_.peers_live : cached_.fleet_count);
    g_display->drawString(0, 14, usbPeer);
    String linkLine = "L:";
    if (cached_.link_ok) linkLine += "OK";
    else linkLine += "NO";
    if (cached_.last_peer_packet_type && cached_.last_peer_packet_type[0]) {
      linkLine += " ";
      linkLine += cached_.last_peer_packet_type;
    }
    g_display->drawString(0, 28, linkLine);
    if ((cached_.peers_live > 0 ? cached_.peers_live : cached_.fleet_count) == 0 &&
        cached_.connections_zero_reason_short && cached_.connections_zero_reason_short[0]) {
      g_display->drawString(0, 42, cached_.connections_zero_reason_short);
    } else {
      g_display->drawString(0, 42, String("Known:") + String(cached_.peers_known));
    }
    g_display->display();
    return;
  }

  if (!is_cmd && isDirectSingleMode(cached_.mode)) {
    if (cached_.oled_page == 1) {
      drawWifiApPage(cached_);
      g_display->display();
      return;
    }
    drawPageIndicator(cached_, 0);
    g_display->drawString(0, 0, "A.R.G.O. TX");
    g_display->drawString(0, 14, "MODE: SINGLE");
    g_display->drawString(0, 28, cached_.link_ok ? "LoRa: OK" : "LoRa: NO");
    g_display->drawString(0, 42, String("Fleet:") + String(cached_.fleet_count) + " H:" +
                                   String(cached_.link_health));
    g_display->display();
    return;
  }

  if (cached_.oled_page == 0) {
    drawPageIndicator(cached_, 0);
    g_display->drawString(0, 0, String("A.R.G.O. ") + cached_.role);
    if (is_cmd) {
      g_display->drawString(0, 14, cached_.link_ok ? "TX: OK" : "TX: NO");
      g_display->drawString(72, 14, String("H:") + String(cached_.link_health));
    } else {
      g_display->drawString(0, 14, cached_.link_ok ? "Link: OK" : "Link: NO");
      g_display->drawString(72, 14, String("F:") + String(cached_.fleet_count));
    }
    g_display->drawString(0, 28, String(cached_.rssi) + "dBm/" + String(cached_.snr, 1) + "dB");
    if (is_cmd) {
      g_display->drawString(0, 42, cached_.bound_vehicle && cached_.bound_vehicle[0]
                                       ? String("ID:") + cached_.bound_vehicle
                                       : "ID:-");
    } else {
      g_display->drawString(0, 42, cached_.ap_active ? "AP:ON" : "AP:OFF");
      if (cached_.hint && cached_.hint[0]) {
        g_display->drawString(72, 42, cached_.hint);
      }
    }
  } else {
    drawWifiApPage(cached_);
  }
  g_display->display();
}
