/* А.Р.Г.О. — Heltec Commander Web UI v0.3 */
let currentTab = "main";
const state = {
  status: null, protocol: null, diag: null, blocksDiag: null, manual: null, radio: null, logs: null,
  linkHistory: null, fc: null, nav: null, bench: null, passport: null, passportConfig: null,
  passportDraft: null
};
let benchSafetyChecked = false;
const benchChecks = { prop: false, hull: false, kill: false, ops: false };
let passportFormMounted = false;

function esc(s) { return String(s ?? "").replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;"); }
function yesNo(v) { return v ? '<span class="badge badge-ok">да</span>' : '<span class="badge badge-muted">нет</span>'; }
function onlineBadge(v) { return v ? '<span class="badge badge-ok">в сети</span>' : '<span class="badge badge-muted">offline</span>'; }
function healthBadge(s) {
  if (s >= 70) return '<span class="badge badge-ok">' + s + '</span>';
  if (s >= 30) return '<span class="badge badge-warn">' + s + '</span>';
  return '<span class="badge badge-muted">' + s + '</span>';
}
function statusRow(l, v) { return '<div class="status-row"><span class="label">' + esc(l) + '</span><span class="value">' + v + '</span></div>'; }
function card(t, inner) { return '<div class="card"><h2>' + esc(t) + '</h2>' + inner + '</div>'; }
function jsonDetails(t, d) { return d == null ? "" : '<details class="json-details"><summary>' + esc(t) + '</summary><pre>' + esc(JSON.stringify(d, null, 2)) + '</pre></details>'; }
function toast(msg) { const el = document.getElementById("toast"); if (!el) return; el.textContent = msg; el.classList.remove("hidden"); setTimeout(function(){ el.classList.add("hidden"); }, 2500); }
async function api(path, opts) {
  const res = await fetch(path, opts);
  const data = await res.json().catch(function(){ return {}; });
  if (!res.ok) throw new Error(data.reason || data.message || (path + " HTTP " + res.status));
  return data;
}
async function apiPost(path, body) {
  return api(path, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(body || {})
  });
}

function linkStateBadge(state, connected) {
  const s = String(state || "").toLowerCase();
  if (s === "online") return '<span class="badge badge-ok">онлайн</span>';
  if (s === "stale") return '<span class="badge badge-warn">нет свежих данных</span>';
  if (s === "offline") return '<span class="badge badge-muted">офлайн</span>';
  return onlineBadge(connected);
}
function renderMainTab() {
  const s = state.status || {}, p = s.protocol || {};
  const stationOk = !!(s.station_connected || (String(s.identity_state || "").toUpperCase() === "ASSIGNED" && s.vehicle_id));
  const ageMs = s.last_tx_packet_age_ms;
  const ageTxt = (ageMs == null || ageMs < 0) ? "—" : (Math.round(ageMs) + " ms");
  return card("Система",
    statusRow("Прошивка", esc(s.firmware_version)) +
    statusRow("vehicle_id", esc(s.vehicle_id)) +
    statusRow("node_id", esc(s.node_id)) +
    statusRow("identity_state", esc(s.identity_state || "—")) +
    statusRow("Подключён к станции", onlineBadge(stationOk)) +
    statusRow("Mock only", yesNo(s.mock_only)) +
    statusRow("Safe mode", yesNo(s.safe_mode)) +
    statusRow("Failsafe tx_lost", yesNo(s.tx_lost_failsafe)) +
    (s.m19_loopback_enabled
      ? '<p class="warn">' + esc(s.m19_loopback_banner || "M19 loopback active / physical output disabled") + "</p>" +
        statusRow("loopback rx / echo", esc(s.loopback_rx_count ?? 0) + " / " + esc(s.loopback_echo_sent_count ?? 0)) +
        statusRow("loopback reject", esc(s.loopback_reject_count ?? 0)) +
        statusRow("ping rx / pong sent", esc(s.ping_rx_count ?? 0) + " / " + esc(s.pong_sent_count ?? 0)) +
        statusRow("status rx", esc(s.status_rx_count ?? 0)) +
        statusRow("last loopback seq", esc(s.last_loopback_seq ?? "—")) +
        statusRow("last loopback reason", esc(s.last_loopback_reason || "—")) +
        statusRow("last trace_id", esc(s.last_trace_id || "—")) +
        statusRow("physical_output", "false")
      : "")
  ) + card("LoRa",
    statusRow("Радио TX (link)", linkStateBadge(s.transmitter_link_state, s.transmitter_connected)) +
    statusRow("Возраст последнего пакета", esc(ageTxt)) +
    statusRow("Пропуски heartbeat", esc(s.tx_missed_heartbeats ?? 0)) +
    statusRow("TX id", esc(s.last_tx_id || "—")) +
    statusRow("Link health", healthBadge(p.link_health_score ?? 0)) +
    statusRow("RSSI / SNR", esc(p.rssi_last) + " / " + esc(p.snr_last)) +
    statusRow("Duplicates", esc(p.duplicate_count ?? state.protocol?.duplicate_count ?? 0)) +
    statusRow("RX / TX", esc(s.rx_count ?? 0) + " / " + esc(s.tx_count ?? 0)) +
    statusRow("Parse errors", esc(s.parse_errors ?? 0)) +
    statusRow("Drop: packet too large", esc(s.dropped_packet_too_large ?? 0)) +
    statusRow("Drop: route / queue", esc(s.dropped_route_unknown ?? 0) + " / " + esc(s.dropped_queue_full ?? 0)) +
    statusRow("Last drop reason", esc(s.last_drop_reason || "—")) +
    statusRow("Last packet / age", esc(s.last_packet_kind || "—") + " / " + esc(s.last_packet_age_ms ?? "—") + " ms")
  ) + card("Wi‑Fi",
    statusRow("AP", yesNo(s.ap_active)) +
    statusRow("SSID", esc(s.ap_ssid || "—")) +
    '<div class="btn-row"><button type="button" data-action="ap-toggle">' + (s.ap_active ? "Выключить AP" : "Включить AP") + '</button></div>'
  );
}

function renderLinksTab() {
  const p = (state.radio && state.radio.protocol) || (state.status && state.status.protocol) || {};
  const h = state.linkHistory || {};
  let hist = "";
  (h.samples || []).slice(-10).reverse().forEach(function(s) {
    hist += statusRow(new Date(s.timestamp_ms).toLocaleTimeString(), esc(s.rssi) + " dBm / H:" + esc(s.link_health_score));
  });
  return card("Качество канала",
    statusRow("RSSI min/max", esc(p.rssi_min) + " / " + esc(p.rssi_max)) +
    statusRow("SNR min/max", esc(p.snr_min) + " / " + esc(p.snr_max)) +
    statusRow("Packet loss", esc((p.packet_loss_percent || 0).toFixed ? p.packet_loss_percent.toFixed(1) : p.packet_loss_percent) + " %") +
    statusRow("Range RX", esc((state.radio && state.radio.range_rx_count) || 0)) +
    statusRow("Ping rx / Pong tx", esc(p.ping_received_count ?? 0) + " / " + esc(p.pong_sent_count ?? 0))
  ) + card("История связи", hist || "Нет данных") + jsonDetails("Link history", h);
}

function renderFcTab() {
  const f = state.fc || {};
  let body = card("MAVLink → ArduPilot (bench TX + telemetry RX)",
    statusRow("Enabled", yesNo(f.enabled)) +
    statusRow("Transport", esc(f.transport || "uart") + " / " + esc(f.protocol || "mavlink2")) +
    statusRow("UART", esc(f.uart_num) + " TX=" + esc(f.tx_pin) + " RX=" + esc(f.rx_pin) + " @ " + esc(f.baud)) +
    statusRow("Connected", onlineBadge(f.connected)) +
    statusRow("Heartbeat age", esc(f.heartbeat_age_ms ?? "—") + " ms") +
    statusRow("sysid / compid", esc(f.mav_sysid) + " / " + esc(f.mav_compid)) +
    statusRow("Armed", yesNo(f.armed)) +
    statusRow("base_mode", esc(f.base_mode)) +
    statusRow("custom_mode", esc(f.custom_mode)) +
    statusRow("system_status", esc(f.system_status)) +
    statusRow("Battery V", esc(f.battery_voltage_v ?? "—")) +
    statusRow("Battery %", esc(f.battery_remaining_pct ?? "—")) +
    statusRow("GPS fix / sats", esc(f.gps_fix_type ?? 0) + " / " + esc(f.gps_sats ?? 0)) +
    statusRow("RX count / bytes", esc(f.rx_count ?? 0) + " / " + esc(f.rx_bytes ?? 0)) +
    statusRow("Parse errors", esc(f.parse_errors ?? 0)) +
    statusRow("Last STATUSTEXT", esc(f.last_status_text || "—")) +
    statusRow("Last error", esc(f.last_error || "—")) +
    '<div class="btn-row">' +
    '<button type="button" data-action="fc-refresh">Refresh</button>' +
    '<button type="button" class="secondary" data-action="fc-reset-stats">Reset FC stats</button>' +
    '</div>'
  );
  if (!f.connected) {
    body += card("Checklist (FC disconnected)",
      '<ul class="hint">' +
      "<li>TX/RX крест-накрест: CMD GPIO20 TX → FC R3, CMD GPIO19 RX ← FC T3</li>" +
      "<li>Общий GND</li>" +
      "<li>ArduPilot: SERIAL3_PROTOCOL=2 (MAVLink2)</li>" +
      "<li>ArduPilot: SERIAL3_BAUD=57 (57600)</li>" +
      "<li>Использовать UART3 R3/T3 на SpeedyBee (не USB FC)</li>" +
      "<li>Перезагрузить FC после смены параметров</li>" +
      "</ul>"
    );
  }
  return body + jsonDetails("Сырой JSON", f);
}

function renderNavTab() {
  const n = state.nav || {};
  const o = n.outgoing_lora || {};
  const ratioNow = o.tlm_ratio || "std";
  const ratioOpts = [
    ["off", "off (NO_TLM)"],
    ["std", "std (1:8 M19 / 1:4)"],
    ["1:2", "1:2"],
    ["1:4", "1:4"],
    ["1:8", "1:8"],
    ["1:16", "1:16"],
    ["1:32", "1:32"],
    ["1:64", "1:64"]
  ].map(function(pair) {
    return '<option value="' + pair[0] + '"' +
      (pair[0] === ratioNow ? " selected" : "") + ">" + pair[1] + "</option>";
  }).join("");
  let body = card("Навигация (WROOM NavBus)",
    statusRow("Connected", onlineBadge(n.connected)) +
    statusRow("nav_id", esc(n.nav_id || "—")) +
    statusRow("vehicle_id", esc(n.vehicle_id || "—")) +
    statusRow("Heartbeat age", esc(n.heartbeat_age_ms ?? "—") + " ms") +
    statusRow("UART", "RX=" + esc(n.rx_pin) + " TX=" + esc(n.tx_pin) + " @ " + esc(n.baud)) +
    statusRow("Protocol", esc(n.protocol || "—")) +
    statusRow("GPS ok / fix / sats", yesNo(n.gps_ok) + " / " + esc(n.gps_fix ?? 0) + " / " + esc(n.gps_sats ?? 0)) +
    statusRow("Lat / Lon", esc(n.lat ?? "—") + " / " + esc(n.lon ?? "—")) +
    statusRow("IMU ok", yesNo(n.imu_ok)) +
    statusRow("Roll / Pitch / Yaw", esc(n.roll_deg ?? 0) + " / " + esc(n.pitch_deg ?? 0) + " / " + esc(n.yaw_deg ?? 0)) +
    statusRow("rx_count / parse_errors", esc(n.rx_count ?? 0) + " / " + esc(n.parse_errors ?? 0)) +
    statusRow("last_rx_type", esc(n.last_rx_type || "—")) +
    statusRow("last_error", esc(n.last_error || "—")) +
    '<div class="btn-row">' +
    '<button type="button" data-action="nav-refresh">Refresh</button>' +
    '<button type="button" class="secondary" data-action="nav-reset-stats">Reset NAV stats</button>' +
    '</div>'
  ) + card("Outgoing NAV to ARGO (ELRS-style TLM ratio)",
    statusRow("nav_out_enabled", yesNo(o.nav_out_enabled ?? true)) +
    statusRow("tlm_ratio / denom", esc(o.tlm_ratio || "std") + " / " + esc(o.tlm_ratio_denom ?? "—")) +
    statusRow("expected TLM / per-kind Hz",
      esc((o.tlm_expected_hz != null) ? Number(o.tlm_expected_hz).toFixed(2) : "—") + " / " +
      esc((o.tlm_per_kind_hz != null) ? Number(o.tlm_per_kind_hz).toFixed(2) : "—")) +
    statusRow("link slot / nonce", esc(o.tlm_link_slot_ms ?? 250) + " ms / " + esc(o.tlm_link_nonce ?? 0)) +
    statusRow("slots offered / skipped(off)", esc(o.tlm_slots_offered ?? 0) + " / " +
      esc(o.tlm_slots_skipped_off ?? 0)) +
    statusRow("last_nav_out_type / seq", esc(o.last_nav_out_type || "—") + " / " +
      esc(o.last_nav_out_seq ?? "—")) +
    statusRow("last_nav_out_age_ms", esc(o.last_nav_out_age_ms ?? "—") + " ms") +
    statusRow("last_nav_out_has_lat_lon", yesNo(o.last_nav_out_has_lat_lon)) +
    statusRow("last_nav_out_lat / lon", esc(o.last_nav_out_lat ?? "—") + " / " +
      esc(o.last_nav_out_lon ?? "—")) +
    statusRow("last_nav_out_has_imu", yesNo(o.last_nav_out_has_imu)) +
    statusRow("last_nav_out_payload_bytes", esc(o.last_nav_out_payload_bytes ?? 0) + " B") +
    statusRow("last_nav_out_drop_reason", esc(o.last_nav_out_drop_reason || "—")) +
    statusRow("Политика", esc(o.policy || "—")) +
    statusRow("Каденс air / на тип", esc(o.compact_interval_ms ?? "—") + " / " +
      esc(o.per_kind_interval_ms ?? "—") + " ms") +
    statusRow("Редкий full fallback", esc(o.full_fallback_interval_ms ?? "—") + " ms") +
    statusRow("ng GPS / ni IMU / full", esc(o.ng_sent ?? 0) + " / " +
      esc(o.ni_sent ?? 0) + " / " + esc(o.full_sent ?? 0)) +
    statusRow("Последний размер ng / ni / full", esc(o.ng_last_bytes ?? 0) + " / " +
      esc(o.ni_last_bytes ?? 0) + " / " + esc(o.full_last_bytes ?? 0) + " B") +
    statusRow("MTU / ошибки TX", esc(o.max_packet_bytes ?? 220) + " B / " +
      esc(o.send_failures ?? 0)) +
    statusRow("Следующий compact", esc(o.next_kind || "—")) +
    '<label class="hint">TLM ratio (как ELRS): управление/link primary, телеметрия по квоте</label>' +
    '<div class="btn-row">' +
    '<select id="tlmRatioSelect">' + ratioOpts + '</select>' +
    '<button type="button" data-action="tlm-ratio-apply">Применить ratio</button>' +
    '</div>' +
    '<p class="hint">veh_hb 1 Гц остаётся (link presence). ng/ni чередуются только в TLM-слотах. ' +
    'Богатые ratio (1:2/1:4) редко добавляют fc/peri/vt/full. Control/ack/pong не режутся.</p>'
  );
  if (!n.connected) {
    body += card("Checklist (NAV disconnected)",
      '<ul class="hint">' +
      "<li>WROOM TX → CMD GPIO33 (NavBus RX)</li>" +
      "<li>GND общий</li>" +
      "<li>baud 115200</li>" +
      "<li>NAV WROOM реально шлёт JSON Lines (nav_hb / nav_gps / nav_imu)</li>" +
      "<li>Не использовать GPS UART (GPIO16/17) для NavBus — на WROOM NavBus TX=25 RX=26</li>" +
      "</ul>"
    );
  }
  return body + jsonDetails("Сырой JSON", n);
}

function renderVescTab() {
  const v = state.vesc || {};
  let body = card("VESC Gateway (telemetry / config only)",
    '<p class="warn">Read-only. No motor / duty / current / RPM commands from Commander.</p>' +
    statusRow("Gateway detected", onlineBadge(v.gateway_detected)) +
    statusRow("Online", onlineBadge(v.online)) +
    statusRow("gateway_id / fw", esc(v.gateway_id || "—") + " / " + esc(v.fw || "—")) +
    statusRow("vehicle_id", esc(v.vehicle_id || "—")) +
    statusRow("last_hello_ms", esc(v.last_hello_ms ?? "—")) +
    statusRow("Telemetry age", esc(v.age_ms ?? "—") + " ms") +
    statusRow("RX lines / parse_errors", esc(v.rx_lines ?? 0) + " / " + esc(v.parse_errors ?? 0)) +
    statusRow("VIN / ib / im", esc(v.vin ?? "—") + " V / " + esc(v.ib ?? v.battery_current ?? "—") + " A / " +
      esc(v.im ?? v.motor_current ?? "—") + " A") +
    statusRow("Power / duty / ERPM", esc(v.input_power ?? "—") + " W / " + esc(v.duty ?? "—") + " / " +
      esc(v.erpm ?? "—")) +
    statusRow("temp_mos / temp_motor", esc(v.temp_mos ?? "—") + " / " + esc(v.temp_motor ?? "—") + " °C") +
    statusRow("Fault", esc(v.fault_code ?? 0) + (v.last_fault != null ? " (prev " + esc(v.last_fault) + ")" : "")) +
    statusRow("BLE connected", yesNo(v.ble_connected)) +
    statusRow("Config session", yesNo(v.config_session)) +
    statusRow("Polling / paused", yesNo(v.polling) + " / " + yesNo(v.polling_paused)) +
    statusRow("Source", esc(v.source || "—")) +
    statusRow("UART", "RX=" + esc(v.rx_pin) + " TX=" + esc(v.tx_pin) + " UART" + esc(v.uart_num) +
      " @ " + esc(v.baud)) +
    statusRow("crc / frame / rejected", esc(v.crc_errors ?? 0) + " / " + esc(v.frame_errors ?? 0) +
      " / " + esc(v.rejected_motor_cmds ?? 0)) +
    statusRow("last_rx_type", esc(v.last_rx_type || "—")) +
    statusRow("last_error", esc(v.last_error || "—")) +
    '<div class="btn-row">' +
    '<button type="button" data-action="vesc-refresh">Refresh status</button>' +
    '<button type="button" class="secondary" data-action="vesc-reset-stats">Clear counters</button>' +
    '</div>'
  );
  if (!v.gateway_detected && !v.online) {
    body += card("Checklist (VESC gateway quiet)",
      '<ul class="hint">' +
      "<li>Gateway TX → Heltec CMD GPIO39 (VESC RX)</li>" +
      "<li>GND общий</li>" +
      "<li>baud 115200, JSON Lines</li>" +
      "<li>Не использовать NavBus GPIO33/34 для VESC</li>" +
      "<li>Только телеметрия — моторные команды отклоняются</li>" +
      "</ul>"
    );
  }
  return body + jsonDetails("Сырой JSON", v);
}

function renderBenchTab() {
  const b = state.bench || {};
  const fcOk = !!(b.fc_connected);
  const controlsEnabled = benchSafetyChecked && b.enabled && fcOk;
  const checks =
    '<label class="check"><input type="checkbox" data-bench-check="prop"' + (benchChecks.prop ? " checked" : "") + "> propeller removed</label>" +
    '<label class="check"><input type="checkbox" data-bench-check="hull"' + (benchChecks.hull ? " checked" : "") + "> hull fixed</label>" +
    '<label class="check"><input type="checkbox" data-bench-check="kill"' + (benchChecks.kill ? " checked" : "") + "> power kill switch ready</label>" +
    '<label class="check"><input type="checkbox" data-bench-check="ops"' + (benchChecks.ops ? " checked" : "") + "> operator clear</label>" +
    '<label class="check"><input type="checkbox" data-bench-check="fc" ' + (fcOk ? "checked disabled" : "disabled") + "> FC connected</label>";

  let body =
    '<p class="warn danger-banner">Сухой тест. Винт снят. Лодка закреплена. Питание под контролем.</p>' +
    card("Bench status",
      statusRow("Enabled", yesNo(b.enabled)) +
      statusRow("FC connected", onlineBadge(b.fc_connected)) +
      statusRow("Active", esc(b.active_test || "OFF")) +
      statusRow("Last command", esc(b.last_command || "—")) +
      statusRow("Last ACK", esc(b.last_ack_result || "—")) +
      statusRow("Last error", esc(b.last_error || "—")) +
      statusRow("Limits motor", esc((b.limits && b.limits.motor_max_percent) || 10) + "% / " +
        esc((b.limits && b.limits.motor_max_duration_ms) || 3000) + " ms") +
      statusRow("Limits rudder PWM", esc((b.limits && b.limits.rudder_min_pwm) || 1300) + ".." +
        esc((b.limits && b.limits.rudder_max_pwm) || 1700) + " trim=" +
        esc((b.limits && b.limits.rudder_trim_pwm) || 1500)) +
      '<div class="btn-row"><button type="button" data-action="bench-refresh">Refresh status</button></div>'
    ) +
    card("Safety checklist", checks +
      '<p class="hint">Управление разблокируется только после всех галочек и FC connected.</p>') +
    card("Controls",
      '<div class="btn-row">' +
      '<button type="button" data-action="bench-rudder-left" ' + (controlsEnabled ? "" : "disabled") + ">Rudder left small</button>" +
      '<button type="button" data-action="bench-rudder-center" ' + (controlsEnabled ? "" : "disabled") + ">Rudder center</button>" +
      '<button type="button" data-action="bench-rudder-right" ' + (controlsEnabled ? "" : "disabled") + ">Rudder right small</button>" +
      "</div>" +
      '<div class="btn-row">' +
      '<button type="button" data-action="bench-motor-1s" ' + (controlsEnabled ? "" : "disabled") + ">Motor 5% 1s</button>" +
      '<button type="button" data-action="bench-motor-2s" ' + (controlsEnabled ? "" : "disabled") + ">Motor 5% 2s</button>" +
      '<button type="button" class="danger" data-action="bench-kill">KILL</button>' +
      "</div>" +
      '<p class="hint">Подтверждения: RUDDER_BENCH_NO_HANDS / MOTOR_BENCH_PROP_REMOVED. Нет LoRa / NSU / NAV / pult управления.</p>'
    );
  if (b.autopilot_denied) {
    body = '<p class="warn">ArduPilot denied command (например DO_SET_SERVO если выход занят steering). Не обходим автоматически.</p>' + body;
  }
  return body + jsonDetails("Сырой JSON", b);
}

function renderProtocolTab() {
  const pr = state.protocol || {}, st = pr.state || {};
  return card("LoRa JSON Lines v0.3",
    statusRow("Max packet", esc(pr.max_lora_packet_bytes ?? 220) + " B") +
    statusRow("Parse errors", esc(st.parse_errors ?? 0)) +
    statusRow("Duplicates", esc(pr.duplicate_count ?? 0)) +
    statusRow("Last RX", esc(st.last_rx_type || "—")) +
    '<div class="btn-row"><button type="button" class="secondary" data-action="reset-stats">Сброс статистики</button></div>'
  ) + jsonDetails("Сырой JSON", pr);
}

function renderBlocksDiagTab() {
  const b = state.blocksDiag || {};
  const nav = b.navigation || {};
  const fc = b.flight_controller || {};
  const peri = b.peripherals || [];
  const navReason = nav.reason_ru || nav.reason || "протокол не определён";
  const fcReason = fc.reason_ru || fc.reason || "не получен heartbeat";
  let periHtml = "";
  if (!peri.length) {
    periHtml = statusRow("Список", "устройств не найдено");
  } else {
    periHtml = peri.map(function(d) {
      const st = d.status || "unknown";
      const reason = d.reason_ru ? (" — " + d.reason_ru) : "";
      return statusRow(
        (d.device_id || "?") + " / " + (d.device_type || "?"),
        esc(st) + " · " + esc(d.bus || "—") + reason
      );
    }).join("");
  }
  return card("Диагностика подключённых блоков",
    "<p class=\"hint\">Только чтение. Управление и запись параметров FC отключены до M19.</p>" +
    statusRow("hardware_uid", esc(b.hardware_uid || "—")) +
    statusRow("TX linked", yesNo(b.tx_linked))
  ) + card("A. Навигационный блок",
    statusRow("Состояние", esc(nav.state || "неизвестно")) +
    statusRow("Шина", esc(nav.bus || "unknown")) +
    statusRow("Порт", esc(nav.port || "—")) +
    statusRow("UART", esc(nav.uart_num != null ? nav.uart_num : "—")) +
    statusRow("Baudrate", esc(nav.baudrate || "—")) +
    statusRow("Протокол", esc(nav.protocol || "—")) +
    statusRow("Последнее сообщение", esc(nav.last_message || "—")) +
    statusRow("GPS fix", yesNo(!!nav.gps_fix)) +
    statusRow("Спутники", esc(nav.satellites != null ? nav.satellites : "—")) +
    statusRow("Широта", esc(nav.latitude != null ? nav.latitude : "—")) +
    statusRow("Долгота", esc(nav.longitude != null ? nav.longitude : "—")) +
    statusRow("Скорость", esc(nav.speed_mps != null ? nav.speed_mps : "—")) +
    statusRow("Курс", esc(nav.course_deg != null ? nav.course_deg : "—")) +
    statusRow("last_seen age ms", esc(nav.last_seen_age_ms != null ? nav.last_seen_age_ms : "—")) +
    statusRow("Причина", esc((nav.state_code === "connected" || nav.gps_fix) ? (nav.reason_ru || "—") : navReason))
  ) + card("B. Полётный контроллер",
    statusRow("Состояние", esc(fc.state || "неизвестно")) +
    statusRow("Шина", esc(fc.bus || "—")) +
    statusRow("Порт", esc(fc.port || "—")) +
    statusRow("Baudrate", esc(fc.baudrate || "—")) +
    statusRow("MAVLink heartbeat", yesNo(!!fc.mavlink_heartbeat_seen)) +
    statusRow("SYSID", esc(fc.sysid != null ? fc.sysid : "—")) +
    statusRow("Component ID", esc(fc.compid != null ? fc.compid : "—")) +
    statusRow("Mode", esc(fc.mode != null ? fc.mode : "—")) +
    statusRow("Armed (чтение)", yesNo(!!fc.armed_readonly)) +
    statusRow("Battery V", esc(fc.battery_voltage != null ? fc.battery_voltage : "—")) +
    statusRow("Battery %", esc(fc.battery_percent != null ? fc.battery_percent : "—")) +
    statusRow("last_seen age ms", esc(fc.last_seen_age_ms != null ? fc.last_seen_age_ms : "—")) +
    statusRow("Ошибка", esc(fc.error || "—")) +
    statusRow("Причина", esc(fc.state_code === "connected" ? "—" : fcReason))
  ) + card("C. Периферия", periHtml) + jsonDetails("Сырой JSON", b);
}

function renderDiagTab() {
  const d = state.diag || {};
  return card("Диагностика",
    statusRow("Board", esc(d.board)) +
    statusRow("Heap", esc(d.free_heap)) +
    statusRow("LoRa OK", yesNo(d.lora_ok)) +
    statusRow("Range RX total", esc(d.range_rx_count ?? 0)) +
    statusRow("Failsafe", yesNo(d.tx_lost_failsafe)) +
    statusRow("Dedupe count", esc(d.duplicate_count ?? 0)) +
    '<p class="hint">Подключённые блоки: вкладка «Блоки».</p>'
  ) + card("Ручное управление — в разработке",
    '<p class="hint">Приём mock control отключён в основном меню. Мотор/серво не подключены.</p>' +
    statusRow("status", '<span class="badge badge-muted">development</span>') +
    statusRow("control_allowed", yesNo(false))
  ) + jsonDetails("Сырой JSON", d);
}

function renderRawTab() {
  const p = (state.status && state.status.protocol) || {};
  return card("RAW LoRa test",
    statusRow("Last raw RX", esc(p.last_raw_text || "—")) +
    statusRow("Raw TX / RX", esc(p.raw_tx_count ?? 0) + " / " + esc(p.raw_rx_count ?? 0)) +
    '<div class="btn-row"><button type="button" data-action="raw-test">Отправить RAW TEST</button></div>'
  ) + jsonDetails("Сырой JSON", p);
}

function renderServiceTab() {
  return card("Сервис",
    '<div class="btn-row">' +
    '<button type="button" data-action="test-hb">Test heartbeat</button>' +
    '<button type="button" class="secondary" data-action="ap-toggle">Toggle AP</button>' +
    '</div><p class="hint">Range test запускается с TX. CMD отвечает rng_ack автоматически.</p>'
  );
}

function renderLogsTab() {
  const logs = (state.logs && state.logs.entries) || [];
  return card("Логи", logs.slice(-40).reverse().map(function(e){
    return '<div class="log-line">[' + esc(e.level) + '] ' + esc(e.source) + ': ' + esc(e.message) + '</div>';
  }).join(""));
}

function renderPolygonTab() {
  return (window.ArgoJoystickPreview && ArgoJoystickPreview.polygonHtml)
    ? ArgoJoystickPreview.polygonHtml()
    : card("Тестовый полигон", "<p class=\"hint\">joystick_preview.js не загружен</p>");
}

function renderJoystickTab() {
  return '<div id="joy-root"></div>';
}

function renderArduTab() {
  return '<div id="ardu-root"></div>';
}

function readPassportFormDraft() {
  return {
    platform_type: (document.getElementById("pp-platform") || {}).value || "unknown",
    motor_count: Number((document.getElementById("pp-motors") || {}).value || 0),
    controller_name: (document.getElementById("pp-controller") || {}).value || "",
    motor_type: (document.getElementById("pp-motor-type") || {}).value || "",
    motor_model: (document.getElementById("pp-motor-model") || {}).value || "",
    motor_power: (document.getElementById("pp-motor-power") || {}).value || "",
    esc_type: (document.getElementById("pp-esc-type") || {}).value || "",
    esc_model: (document.getElementById("pp-esc-model") || {}).value || "",
    notes: (document.getElementById("pp-notes") || {}).value || ""
  };
}

function bindPassportFormDraft() {
  [
    "pp-platform", "pp-motors", "pp-controller", "pp-motor-type", "pp-motor-model",
    "pp-motor-power", "pp-esc-type", "pp-esc-model", "pp-notes"
  ].forEach(function(id) {
    const el = document.getElementById(id);
    if (!el || el.dataset.draftBound === "1") return;
    el.dataset.draftBound = "1";
    const saveDraft = function() { state.passportDraft = readPassportFormDraft(); };
    el.addEventListener("input", saveDraft);
    el.addEventListener("change", saveDraft);
  });
}

function updatePassportSnapshotOnly() {
  const pre = document.getElementById("pp-snapshot-pre");
  if (pre && state.passport != null) {
    pre.textContent = JSON.stringify(state.passport, null, 2);
  }
}

function renderPassportTab() {
  const c = state.passportDraft || state.passportConfig || {};
  const plat = c.platform_type || "unknown";
  const mc = c.motor_count == null ? 0 : c.motor_count;
  return card("Паспорт аппарата",
    "<p class=\"hint\">Настройки сохраняются в NVS командира (local only). После сохранения паспорт отправляется в А.Р.Г.О автоматически. Форма не сбрасывается при автообновлении.</p>" +
    (c.warning ? statusRow("Предупреждение", esc(c.warning)) : "") +
    "<label>Платформа</label>" +
    "<select id=\"pp-platform\">" +
      ["boat","rover","fpv","airplane","unknown"].map(function(v){
        return "<option value=\""+v+"\""+(plat===v?" selected":"")+">"+v+"</option>";
      }).join("") +
    "</select>" +
    "<label>Количество двигателей</label>" +
    "<select id=\"pp-motors\">" +
      [1,2,3,4,-1].map(function(v){
        const label = v === -1 ? "другое / custom" : String(v);
        return "<option value=\""+v+"\""+(Number(mc)===v?" selected":"")+">"+label+"</option>";
      }).join("") +
    "</select>" +
    "<label>Контроллер (текст)</label>" +
    "<input id=\"pp-controller\" type=\"text\" autocomplete=\"off\" placeholder=\"Pixhawk / Matek / SpeedyBee / custom\" value=\""+esc(c.controller_name||"")+"\"/>" +
    "<label>Тип двигателя</label>" +
    "<input id=\"pp-motor-type\" type=\"text\" autocomplete=\"off\" value=\""+esc(c.motor_type||"")+"\"/>" +
    "<label>Модель двигателя</label>" +
    "<input id=\"pp-motor-model\" type=\"text\" autocomplete=\"off\" value=\""+esc(c.motor_model||"")+"\"/>" +
    "<label>Мощность</label>" +
    "<input id=\"pp-motor-power\" type=\"text\" autocomplete=\"off\" value=\""+esc(c.motor_power||"")+"\"/>" +
    "<label>ESC type / model</label>" +
    "<input id=\"pp-esc-type\" type=\"text\" autocomplete=\"off\" value=\""+esc(c.esc_type||"")+"\"/>" +
    "<input id=\"pp-esc-model\" type=\"text\" autocomplete=\"off\" value=\""+esc(c.esc_model||"")+"\"/>" +
    "<label>Notes</label>" +
    "<input id=\"pp-notes\" type=\"text\" autocomplete=\"off\" value=\""+esc(c.notes||"")+"\"/>" +
    "<div class=\"btn-row\"><button type=\"button\" data-action=\"passport-save\">Сохранить паспорт</button>" +
    "<button type=\"button\" data-action=\"passport-refresh\">Обновить</button></div>"
  ) + card("Текущий passport_snapshot",
    "<details class=\"json-details\" open><summary>passport</summary>" +
    "<pre id=\"pp-snapshot-pre\">" + esc(JSON.stringify(state.passport, null, 2)) + "</pre></details>"
  );
}

const renderers = {
  main: renderMainTab, passport: renderPassportTab, links: renderLinksTab, fc: renderFcTab, ardu: renderArduTab,
  nav: renderNavTab,
  vesc: renderVescTab,
  bench: renderBenchTab, polygon: renderPolygonTab, joystick: renderJoystickTab,
  protocol: renderProtocolTab, blocks: renderBlocksDiagTab, diag: renderDiagTab, raw: renderRawTab,
  service: renderServiceTab, logs: renderLogsTab
};

function activateTab(name) {
  currentTab = name;
  document.querySelectorAll(".tab").forEach(function(t) {
    t.classList.toggle("active", t.getAttribute("data-tab") === name);
  });
}

function renderTab() {
  if (currentTab !== "joystick" && window.ArgoJoystickPreview) {
    ArgoJoystickPreview.hide();
  }
  if (currentTab !== "ardu" && window.ArgoArduUi) {
    ArgoArduUi.hide();
  }
  if (currentTab === "joystick" && document.getElementById("joy-root") && document.getElementById("joy-conn")) {
    if (window.ArgoJoystickPreview) ArgoJoystickPreview.mount(document.getElementById("joy-root"), toast);
    bindActions();
    return;
  }
  // Passport: keep mounted form stable (do not wipe while typing).
  if (currentTab === "passport" && passportFormMounted && document.getElementById("pp-platform")) {
    updatePassportSnapshotOnly();
    bindActions();
    bindPassportFormDraft();
    return;
  }
  if (currentTab !== "passport") {
    passportFormMounted = false;
  }
  document.getElementById("tab-content").innerHTML = (renderers[currentTab] || function(){return "";})();
  if (currentTab === "passport") {
    passportFormMounted = true;
  }
  if (currentTab === "joystick" && window.ArgoJoystickPreview) {
    ArgoJoystickPreview.mount(document.getElementById("joy-root"), toast);
  }
  if (currentTab === "ardu" && window.ArgoArduUi) {
    ArgoArduUi.mount(document.getElementById("ardu-root"), toast);
  }
  bindActions();
  if (currentTab === "passport") bindPassportFormDraft();
}

function syncBenchChecks() {
  ["prop", "hull", "kill", "ops"].forEach(function(k) {
    const el = document.querySelector('[data-bench-check="' + k + '"]');
    if (el) benchChecks[k] = !!el.checked;
  });
  const fc = document.querySelector('[data-bench-check="fc"]');
  benchSafetyChecked =
    benchChecks.prop && benchChecks.hull && benchChecks.kill && benchChecks.ops && !!(fc && fc.checked);
}

async function refreshAll() {
  if (currentTab === "joystick") {
    renderTab();
    return;
  }
  if (currentTab === "ardu") {
    // Live polling is handled inside ardu_ui.js
    if (!document.getElementById("ardu-root") || !document.getElementById("ardu-root").children.length) {
      renderTab();
    }
    return;
  }
  // Passport editing: never rebuild the form on the 3s poll — only soft-update snapshot.
  if (currentTab === "passport") {
    try {
      state.status = await api("/api/status");
      const fw = document.getElementById("fw-version");
      if (fw && state.status) fw.textContent = state.status.firmware_version || "";
      state.passport = await api("/api/passport");
      if (!passportFormMounted || !document.getElementById("pp-platform")) {
        if (!state.passportDraft) {
          state.passportConfig = await api("/api/passport/config");
        }
        passportFormMounted = false;
        renderTab();
      } else {
        updatePassportSnapshotOnly();
      }
    } catch (e) { /* keep form usable offline */ }
    return;
  }
  state.status = await api("/api/status");
  state.protocol = await api("/api/protocol");
  state.diag = await api("/api/diag");
  state.blocksDiag = await api("/api/blocks-diag");
  state.logs = await api("/api/logs");
  state.radio = await api("/api/radio");
  state.fc = await api("/api/fc/status");
  state.nav = await api("/api/nav/status");
  state.vesc = await api("/api/vesc/status");
  state.bench = await api("/api/bench/status");
  if (currentTab === "links") state.linkHistory = await api("/api/link-history");
  const fw = document.getElementById("fw-version");
  if (fw && state.status) fw.textContent = state.status.firmware_version || "";
  renderTab();
}

function bindActions() {
  document.querySelectorAll("[data-bench-check]").forEach(function(el) {
    if (el.disabled) return;
    el.onchange = function() {
      syncBenchChecks();
      renderTab();
    };
  });
  if (currentTab === "bench") syncBenchChecks();

  document.querySelectorAll("[data-action]").forEach(function(btn) {
    btn.onclick = async function() {
      try {
        const a = btn.getAttribute("data-action");
        if (a === "goto-joystick") { activateTab("joystick"); return refreshAll(); }
        if (a === "ap-toggle") await api(state.status.ap_active ? "/api/ap/off" : "/api/ap/on", { method: "POST" });
        else if (a === "raw-test") await api("/api/protocol/raw-test", { method: "POST" });
        else if (a === "reset-stats") await api("/api/protocol/reset-stats", { method: "POST" });
        else if (a === "test-hb") await api("/api/radio-protocol/send-test-heartbeat", { method: "POST" });
        else if (a === "fc-refresh") { state.fc = await api("/api/fc/status"); toast("FC refreshed"); return renderTab(); }
        else if (a === "fc-reset-stats") await api("/api/fc/reset-stats", { method: "POST" });
        else if (a === "nav-refresh") {
          state.nav = await api("/api/nav/status");
          toast("NAV refreshed");
          const sel = document.getElementById("tlmRatioSelect");
          if (sel && state.nav && state.nav.outgoing_lora) {
            sel.value = state.nav.outgoing_lora.tlm_ratio || "std";
          }
          return renderTab();
        }
        else if (a === "tlm-ratio-apply") {
          const sel = document.getElementById("tlmRatioSelect");
          const ratio = sel ? sel.value : "std";
          await api("/api/nav/tlm-ratio", {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({ tlm_ratio: ratio })
          });
          state.nav = await api("/api/nav/status");
          toast("TLM ratio: " + ratio);
          return renderTab();
        }
        else if (a === "nav-reset-stats") await api("/api/nav/reset-stats", { method: "POST" });
        else if (a === "vesc-refresh") { state.vesc = await api("/api/vesc/status"); toast("VESC refreshed"); return renderTab(); }
        else if (a === "vesc-reset-stats") await api("/api/vesc/reset-stats", { method: "POST" });
        else if (a === "bench-refresh") { state.bench = await api("/api/bench/status"); toast("Bench refreshed"); return renderTab(); }
        else if (a === "bench-rudder-left") await apiPost("/api/bench/rudder-test", { confirm: "RUDDER_BENCH_NO_HANDS", servo: 1, pwm: 1400, duration_ms: 1000 });
        else if (a === "bench-rudder-center") await apiPost("/api/bench/rudder-test", { confirm: "RUDDER_BENCH_NO_HANDS", servo: 1, pwm: 1500, duration_ms: 500 });
        else if (a === "bench-rudder-right") await apiPost("/api/bench/rudder-test", { confirm: "RUDDER_BENCH_NO_HANDS", servo: 1, pwm: 1600, duration_ms: 1000 });
        else if (a === "bench-motor-1s") await apiPost("/api/bench/motor-test", { confirm: "MOTOR_BENCH_PROP_REMOVED", motor: 1, throttle_percent: 5, duration_ms: 1000 });
        else if (a === "bench-motor-2s") await apiPost("/api/bench/motor-test", { confirm: "MOTOR_BENCH_PROP_REMOVED", motor: 1, throttle_percent: 5, duration_ms: 2000 });
        else if (a === "bench-kill") await api("/api/bench/kill", { method: "POST" });
        else if (a === "passport-refresh") {
          state.passportDraft = null;
          state.passportConfig = await api("/api/passport/config");
          state.passport = await api("/api/passport");
          passportFormMounted = false;
          toast("Паспорт обновлён");
          return renderTab();
        }
        else if (a === "passport-save") {
          const body = readPassportFormDraft();
          state.passportConfig = await apiPost("/api/passport/config", body);
          state.passportDraft = null;
          state.passport = await api("/api/passport");
          passportFormMounted = false;
          toast("Паспорт сохранён в NVS");
          return renderTab();
        }
        toast("OK");
        await refreshAll();
      } catch (e) { toast(String(e.message || e)); }
    };
  });
}

(function bootFromPath() {
  const path = (location.pathname || "").replace(/\/+$/, "");
  if (path === "/argo/joystick") activateTab("joystick");
  else if (path === "/argo/test-polygon") activateTab("polygon");
})();

document.getElementById("tabs").addEventListener("click", function(ev) {
  const btn = ev.target.closest(".tab"); if (!btn) return;
  const next = btn.getAttribute("data-tab");
  if (currentTab === "passport" && next !== "passport" && document.getElementById("pp-platform")) {
    state.passportDraft = readPassportFormDraft();
  }
  if (next === "passport") {
    passportFormMounted = false;
  }
  activateTab(next);
  refreshAll().catch(function(e){ toast(String(e)); });
});
refreshAll().catch(function(e){ toast(String(e)); });
setInterval(function(){ refreshAll().catch(function(){}); }, 3000);
