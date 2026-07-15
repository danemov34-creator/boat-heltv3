/* А.Р.Г.О. — Heltec Commander Web UI v0.3 */
let currentTab = "main";
const state = {
  status: null, protocol: null, diag: null, manual: null, radio: null, logs: null,
  linkHistory: null, fc: null, nav: null, bench: null
};
let benchSafetyChecked = false;
const benchChecks = { prop: false, hull: false, kill: false, ops: false };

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

function renderMainTab() {
  const s = state.status || {}, p = s.protocol || {};
  return card("Система",
    statusRow("Прошивка", esc(s.firmware_version)) +
    statusRow("vehicle_id", esc(s.vehicle_id)) +
    statusRow("node_id", esc(s.node_id)) +
    statusRow("Mock only", yesNo(s.mock_only)) +
    statusRow("Safe mode", yesNo(s.safe_mode)) +
    statusRow("Failsafe tx_lost", yesNo(s.tx_lost_failsafe))
  ) + card("LoRa",
    statusRow("TX connected", onlineBadge(s.transmitter_connected)) +
    statusRow("TX id", esc(s.last_tx_id || "—")) +
    statusRow("Link health", healthBadge(p.link_health_score ?? 0)) +
    statusRow("RSSI / SNR", esc(p.rssi_last) + " / " + esc(p.snr_last)) +
    statusRow("Duplicates", esc(p.duplicate_count ?? state.protocol?.duplicate_count ?? 0))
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

function renderDiagTab() {
  const d = state.diag || {};
  return card("Диагностика",
    statusRow("Board", esc(d.board)) +
    statusRow("Heap", esc(d.free_heap)) +
    statusRow("LoRa OK", yesNo(d.lora_ok)) +
    statusRow("Range RX total", esc(d.range_rx_count ?? 0)) +
    statusRow("Failsafe", yesNo(d.tx_lost_failsafe)) +
    statusRow("Dedupe count", esc(d.duplicate_count ?? 0))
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

const renderers = {
  main: renderMainTab, links: renderLinksTab, fc: renderFcTab, ardu: renderArduTab,
  nav: renderNavTab,
  bench: renderBenchTab, polygon: renderPolygonTab, joystick: renderJoystickTab,
  protocol: renderProtocolTab, diag: renderDiagTab, raw: renderRawTab,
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
  document.getElementById("tab-content").innerHTML = (renderers[currentTab] || function(){return "";})();
  if (currentTab === "joystick" && window.ArgoJoystickPreview) {
    ArgoJoystickPreview.mount(document.getElementById("joy-root"), toast);
  }
  if (currentTab === "ardu" && window.ArgoArduUi) {
    ArgoArduUi.mount(document.getElementById("ardu-root"), toast);
  }
  bindActions();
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
  state.status = await api("/api/status");
  state.protocol = await api("/api/protocol");
  state.diag = await api("/api/diag");
  state.logs = await api("/api/logs");
  state.radio = await api("/api/radio");
  state.fc = await api("/api/fc/status");
  state.nav = await api("/api/nav/status");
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
        else if (a === "nav-refresh") { state.nav = await api("/api/nav/status"); toast("NAV refreshed"); return renderTab(); }
        else if (a === "nav-reset-stats") await api("/api/nav/reset-stats", { method: "POST" });
        else if (a === "bench-refresh") { state.bench = await api("/api/bench/status"); toast("Bench refreshed"); return renderTab(); }
        else if (a === "bench-rudder-left") await apiPost("/api/bench/rudder-test", { confirm: "RUDDER_BENCH_NO_HANDS", servo: 1, pwm: 1400, duration_ms: 1000 });
        else if (a === "bench-rudder-center") await apiPost("/api/bench/rudder-test", { confirm: "RUDDER_BENCH_NO_HANDS", servo: 1, pwm: 1500, duration_ms: 500 });
        else if (a === "bench-rudder-right") await apiPost("/api/bench/rudder-test", { confirm: "RUDDER_BENCH_NO_HANDS", servo: 1, pwm: 1600, duration_ms: 1000 });
        else if (a === "bench-motor-1s") await apiPost("/api/bench/motor-test", { confirm: "MOTOR_BENCH_PROP_REMOVED", motor: 1, throttle_percent: 5, duration_ms: 1000 });
        else if (a === "bench-motor-2s") await apiPost("/api/bench/motor-test", { confirm: "MOTOR_BENCH_PROP_REMOVED", motor: 1, throttle_percent: 5, duration_ms: 2000 });
        else if (a === "bench-kill") await api("/api/bench/kill", { method: "POST" });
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
  activateTab(btn.getAttribute("data-tab"));
  refreshAll().catch(function(e){ toast(String(e)); });
});
refreshAll().catch(function(e){ toast(String(e)); });
setInterval(function(){ refreshAll().catch(function(){}); }, 3000);
