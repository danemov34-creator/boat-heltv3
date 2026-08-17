/* А.Р.Г.О. — Heltec Transmitter Web UI — LoRa focus (pult frozen) */
let currentTab = "main";
const state = { status: null, mode: null, fleet: null, protocol: null, diag: null, bind: null, logs: null, linkHistory: null, range: null, radio: null, uiDebug: null, nsu: null, links: null };

function esc(s) { return String(s ?? "").replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;"); }
function yesNo(v) { return v ? '<span class="badge badge-ok">да</span>' : '<span class="badge badge-muted">нет</span>'; }
function onlineBadge(v) { return v ? '<span class="badge badge-ok">в сети</span>' : '<span class="badge badge-muted">offline</span>'; }
function healthBadge(s) { return s >= 70 ? '<span class="badge badge-ok">' + s + '</span>' : (s >= 30 ? '<span class="badge badge-warn">' + s + '</span>' : '<span class="badge badge-muted">' + s + '</span>'); }
function statusRow(l, v) { return '<div class="status-row"><span class="label">' + esc(l) + '</span><span class="value">' + v + '</span></div>'; }
function card(t, inner) { return '<div class="card"><h2>' + esc(t) + '</h2>' + inner + '</div>'; }
function jsonDetails(t, d) { return d == null ? "" : '<details class="json-details"><summary>' + esc(t) + '</summary><pre>' + esc(JSON.stringify(d, null, 2)) + '</pre></details>'; }
function toast(msg) { const el = document.getElementById("toast"); if (!el) return; el.textContent = msg; el.classList.remove("hidden"); setTimeout(function(){ el.classList.add("hidden"); }, 2500); }
async function api(path, opts) {
  const res = await fetch(path, opts);
  const data = await res.json().catch(function(){ return {}; });
  if (!res.ok) throw new Error(data.message || data.error || data.last_mode_change_error || (path + " HTTP " + res.status));
  return data;
}

function renderPultDevBlock() {
  return card("Пульт TX12 — в разработке",
    '<p class="hint">USB HID подтверждён на ПК, но Heltec требует внешнюю USB Host разводку (ESP32-S3 D+/D-, VBUS 5V).</p>' +
    '<p class="hint">Текущая прошивка не использует пульт для управления.</p>' +
    '<p class="hint">DIRECT_SINGLE и manual_control временно отключены. Не используется в режиме шлюза GATEWAY_NSU.</p>' +
    statusRow("pult_status", '<span class="badge badge-muted">development</span>') +
    statusRow("control_allowed", yesNo(false)) +
    statusRow("Experimental env", '<code>heltec_tx_usbhid</code> (не default)'));
}

function checkDuplicateDomIds() {
  const seen = {}, dups = [];
  document.querySelectorAll("[id]").forEach(function(el) {
    if (!el.id) return;
    if (seen[el.id]) { if (!dups.includes(el.id)) dups.push(el.id); } else seen[el.id] = 1;
  });
  state.uiDebug = { duplicate_dom_id_count: dups.length, duplicate_dom_ids: dups };
  if (dups.length) console.warn("Duplicate DOM ids:", dups);
  return state.uiDebug;
}

function renderMainTab() {
  const s = state.status || {}, p = s.protocol || {}, m = state.mode || s.mode || {}, l = s.lora || {};
  const b = state.bind || {};
  const fleet = state.fleet || {};
  const links = state.links || s.links || {};
  const vehicles = fleet.vehicles || [];
  const selected = vehicles.find(function(v) { return v.selected; }) || vehicles[0] || null;
  const bindOk = !!(b.bound || String(b.state || b.bind_state || "").toUpperCase() === "BOUND");
  const idOk = selected && selected.vehicle_id && !String(selected.vehicle_id).toUpperCase().startsWith("UNKNOWN");
  // Station-ready on TX: formal vehicle id + bind (passport/identity lived on commander).
  const stationOk = !!(bindOk && idOk);
  const peersLive = links.peers_live ?? fleet.peers_live ?? s.fleet_online_count ?? 0;
  const zeroReason = links.connections_zero_reason_ru || "";
  return card("Система",
    statusRow("Прошивка", esc(s.firmware_version)) +
    statusRow("Режим", esc(m.operation_mode_label || m.operation_mode || s.operation_mode)) +
    statusRow("Gateway NSU", yesNo(m.gateway_enabled)) +
    statusRow("NSU USB", yesNo(m.nsu_connected || links.usb_nsu_connected)) +
    statusRow("LoRa пиры live", esc(peersLive)) +
    statusRow("Аппарат ↔ станция", onlineBadge(stationOk)) +
    statusRow("Uptime", esc(s.uptime_ms) + " ms") +
    (s.m19_loopback_enabled
      ? '<p class="warn">' + esc(s.m19_loopback_banner || "M19 loopback active / physical output disabled") + "</p>" +
        statusRow("loopback admitted/routed", esc(s.loopback_admitted_count ?? 0) + " / " + esc(s.loopback_routed_count ?? 0)) +
        statusRow("physical_output", "false") +
        statusRow("loopback last drop", esc(s.loopback_last_drop_reason || "—"))
      : "") +
    (peersLive === 0 && zeroReason ? '<p class="warn">' + esc(zeroReason) + "</p>" : "")
  ) + card("LoRa",
    statusRow("Радио (link)", onlineBadge(p.connected)) +
    statusRow("Link health", healthBadge(p.link_health_score ?? 0)) +
    statusRow("RSSI / SNR", esc(p.rssi_last ?? l.rssi_last ?? "—") + " / " + esc(p.snr_last ?? l.snr_last ?? "—")) +
    statusRow("RX / TX", esc(l.rx_count ?? p.rx_count ?? "—") + " / " + esc(l.tx_count ?? p.tx_count ?? "—")) +
    statusRow("Packet loss", esc((p.packet_loss_percent || 0).toFixed ? p.packet_loss_percent.toFixed(1) : p.packet_loss_percent) + "%") +
    statusRow("Parse errors", esc(s.parse_errors ?? 0)) +
    statusRow("Drop: packet too large", esc(s.dropped_packet_too_large ?? 0)) +
    statusRow("Drop: route / queue", esc(s.dropped_route_unknown ?? 0) + " / " + esc(s.dropped_queue_full ?? 0)) +
    statusRow("Last drop reason", esc(s.last_drop_reason || "—")) +
    statusRow("Last packet / age", esc(s.last_packet_kind || "—") + " / " + esc(s.last_packet_age_ms ?? "—") + " ms")
  ) + card("AP",
    statusRow("Web UI", yesNo(m.service_ap_active || s.ap_active)) +
    '<div class="btn-row"><button type="button" data-action="ap-toggle">' + (s.ap_active ? "Выключить AP" : "Включить AP") + '</button></div>');
}

function renderGatewayTab() {
  const n = state.nsu || {}, m = state.mode || {}, s = state.status || {};
  const fleet = state.fleet || {};
  const links = state.links || s.links || {};
  const peers = links.peers || fleet.vehicles || [];
  const usbOk = !!(n.connected_hint || links.usb_nsu_connected || fleet.usb_nsu_connected || m.nsu_connected);
  const peersLive = links.peers_live ?? fleet.peers_live ?? fleet.online_count ?? 0;
  const peersOnline = links.peers_online ?? 0;
  const peersStale = links.peers_stale ?? 0;
  const peersKnown = links.peers_known ?? fleet.peers_known ?? (peers.length || 0);
  const zeroReason = links.connections_zero_reason_ru ||
    (peersLive === 0 ? "Нет LoRa-пиров — дождитесь пакетов с hardware_uid" : "");
  let peerRows = peers.map(function(v) {
    const hid = v.hardware_uid || "—";
    const vid = v.vehicle_id || "—";
    const st = v.link_state || (v.online ? "online" : "offline");
    const lastPkt = v.last_packet_type || links.last_peer_packet_type || "—";
    return "<tr><td>" + esc(hid) + "</td><td>" + esc(vid) + "</td><td>" + onlineBadge(st === "online" || st === "stale") +
      " " + esc(st) + "</td><td>" + esc(v.rssi_last) + "/" + esc(v.snr_last) + "</td><td>" +
      esc(v.last_seen_age_ms) + " ms</td><td>" + esc(lastPkt) + "</td><td>" + yesNo(v.passport_seen) + "</td></tr>";
  }).join("");
  if (!peerRows) {
    peerRows = '<tr><td colspan="7">' + esc(zeroReason) + "</td></tr>";
  }
  return card("Подключения шлюза (наблюдение)",
    statusRow("A. USB А.Р.Г.О ↔ TX", yesNo(usbOk)) +
    statusRow("B. LoRa пиры live (online+stale)", esc(peersLive)) +
    statusRow("  · online / stale / known", esc(peersOnline) + " / " + esc(peersStale) + " / " + esc(peersKnown)) +
    statusRow("Последний пакет пира", esc(links.last_peer_packet_type || "—")) +
    statusRow("Сессия наблюдения", yesNo(usbOk && peersLive > 0)) +
    (peersLive === 0 ? '<p class="warn">' + esc(zeroReason) + "</p>" : "") +
    '<p class="hint">Локальная привязка в А.Р.Г.О и bind_req не считаются физическим подключением на шлюзе.</p>' +
    '<table class="data-table"><thead><tr><th>hardware_uid</th><th>vehicle_id</th><th>LoRa</th><th>RSSI/SNR</th><th>Age</th><th>Last pkt</th><th>Passport</th></tr></thead><tbody>' +
    peerRows + "</tbody></table>"
  ) + card("USB Serial uplink (НСУ А.Р.Г.О.)",
    statusRow("Enabled", yesNo(n.enabled)) +
    statusRow("Transport", esc(n.transport || "usb_serial")) +
    statusRow("Protocol", esc(n.protocol || "json_lines_v0")) +
    statusRow("USB protocol mode", yesNo(n.usb_protocol_mode)) +
    statusRow("Debug on USB Serial", yesNo(n.debug_logs_on_usb_serial)) +
    statusRow("Connected hint", yesNo(n.connected_hint)) +
    statusRow("Operation mode", esc(m.operation_mode || "GATEWAY_NSU")) +
    statusRow("Gateway", yesNo(m.gateway_enabled))
  ) + card("Статистика",
    statusRow("RX / TX lines", esc(n.rx_lines) + " / " + esc(n.tx_lines)) +
    statusRow("Parse errors", esc(n.parse_errors)) +
    statusRow("Oversized lines", esc(n.oversized_lines)) +
    statusRow("Routed → LoRa", esc(n.routed_to_lora_count)) +
    statusRow("Forwarded ← LoRa", esc(n.forwarded_from_lora_count)) +
    statusRow("NAV ng GPS / ni IMU / full", esc(n.nav_gps_forwarded_count ?? 0) + " / " +
      esc(n.nav_imu_forwarded_count ?? 0) + " / " + esc(n.nav_full_forwarded_count ?? 0)) +
    statusRow("NAV ng/ni RX", esc(n.nav_gps_rx_count ?? 0) + " / " + esc(n.nav_imu_rx_count ?? 0)) +
    statusRow("NAV drop unknown/too_large", esc(n.nav_drop_unknown_kind ?? 0) + " / " +
      esc(n.nav_drop_payload_too_large ?? 0)) +
    statusRow("Last NAV drop reason", esc(n.last_nav_drop_reason || "—")) +
    statusRow("Rejected control", esc(n.rejected_control_count)) +
    statusRow("Last RX type", esc(n.last_rx_type || "—")) +
    statusRow("Last TX type", esc(n.last_tx_type || "—")) +
    statusRow("Last error", esc(n.last_error || "—")) +
    statusRow("Last route error", esc(n.last_route_error || "—"))
  ) + card("Последнее сообщение NSU",
    '<pre class="mono">' + esc(n.last_rx_line_preview || "—") + '</pre>'
  ) + card("Действия",
    '<div class="btn-row"><button type="button" data-action="nsu-reset">Reset stats</button><button type="button" data-action="nsu-test">Send test to NSU</button><button type="button" class="secondary" data-action="ping">Ping vehicle</button><button type="button" class="secondary" data-action="links-refresh">Обновить пиры</button></div>'
  ) + card("Примеры JSON Lines (ноутбук → COM)",
    '<pre class="mono">{"v":1,"src":"nsu","dst":"tx","t":"get_links","mid":"nsu-links-001","p":{}}\n' +
    '{"v":1,"src":"nsu","dst":"BOAT-001","t":"ping","mid":"nsu-001","ts":0,"p":{}}\n' +
    '{"v":1,"src":"nsu","dst":"BOAT-001","t":"request_status","mid":"nsu-002","ts":0,"p":{}}\n' +
    '{"v":1,"src":"nsu","dst":"BOAT-001","t":"raw_test","mid":"nsu-003","ts":0,"p":{"txt":"HELLO"}}</pre>' +
    '<p class="hint">Тест с ПК: <code>python tools/nsu_usb_gateway_test.py --port COMx --ping BOAT-001</code></p>'
  ) + jsonDetails("NSU uplink JSON", n) + jsonDetails("Links/peers JSON", links);
}

function renderFleetTab() {
  const fleet = state.fleet || {}, b = state.bind || {};
  const vehicles = fleet.vehicles || [];
  let rows = vehicles.map(function(v) {
    const formal = v.vehicle_id && !String(v.vehicle_id).toUpperCase().startsWith("UNKNOWN");
    const stationOk = !!(v.station_connected || (formal && (v.bound || v.identity_assigned)));
    return "<tr><td>" + esc(v.vehicle_id) + (v.selected ? " ★" : "") + "</td><td>" + onlineBadge(stationOk) + "</td><td>" + onlineBadge(v.online) + "</td><td>" + healthBadge(v.link_health_score ?? 0) + "</td><td>" + esc(v.rssi_last) + "/" + esc(v.snr_last) + "</td><td>" + esc(v.last_seen_age_ms) + " ms</td><td>" + esc(v.heartbeat_count ?? 0) + "</td><td>" + yesNo(v.bound) + "</td></tr>";
  }).join("");
  if (!rows) rows = '<tr><td colspan="8">Нет лодок в реестре — дождитесь veh_hb</td></tr>';
  return card("Fleet registry",
    statusRow("Online", esc(fleet.online_count || 0)) +
    statusRow("Selected", esc(fleet.selected_vehicle_id || "none")) +
    statusRow("Bind", esc(b.state || b.bind_state || "UNBOUND")) +
    '<div class="btn-row"><button type="button" data-action="ping">Ping</button><button type="button" class="secondary" data-action="refresh-fleet">Обновить</button></div>' +
    '<table class="data-table"><thead><tr><th>ID</th><th>К станции</th><th>Радио</th><th>Health</th><th>RSSI/SNR</th><th>Age</th><th>HB</th><th>Bound</th></tr></thead><tbody>' + rows + '</tbody></table>'
  ) + jsonDetails("Fleet JSON", fleet);
}

function capBadge(on, label) {
  return on ? '<span class="badge badge-ok">' + esc(label) + '</span>' : '<span class="badge badge-muted">' + esc(label) + '</span>';
}

function renderLinksTab() {
  const s = state.status || {}, p = state.protocol || {}, l = (state.diag && state.diag.lora) || s.lora || {}, lk = state.links || s.links || {};
  const links = lk.links || [];
  let linkRows = links.map(function(x) {
    const caps = x.capabilities || {};
    return "<tr><td>" + esc(x.name) + (x.selected ? " ★" : "") + "</td><td>" + onlineBadge(x.available) + "</td><td>" + healthBadge(x.health_score ?? 0) + "</td><td>" + esc(x.rssi_last ?? "—") + "/" + esc(x.snr_last ?? "—") + "</td><td>" + esc(x.packet_loss_percent ?? 0) + "%</td><td>" + esc(x.rtt_last_ms ?? 0) + " ms</td><td>" + esc(x.last_seen_age_ms) + "</td><td>" + esc(x.tx_power_dbm) + " dBm</td><td>" + esc(x.warning || x.status_note || "") + "</td><td>" +
      capBadge(caps.rssi, "RSSI") + " " + capBadge(caps.tx_power_control, "PWR") + " " + capBadge(caps.range_test, "RNG") + "</td></tr>";
  }).join("");
  if (!linkRows) linkRows = '<tr><td colspan="10">Нет каналов</td></tr>';
  const policyOpts = ["AUTO","MANUAL","DUAL_SAFE","FAILOVER","BROADCAST_ALL_SAFE"].map(function(m) {
    const dis = (m !== "AUTO" && m !== "MANUAL") ? " disabled" : "";
    const sel = (lk.policy_mode === m) ? " selected" : "";
    return '<option value="' + m + '"' + dis + sel + '>' + m + (dis ? " (dev)" : "") + '</option>';
  }).join("");
  const primaryOpts = links.map(function(x) {
    return '<option value="' + esc(x.name) + '"' + (lk.primary_link === x.name || lk.active_link === x.name ? " selected" : "") + '>' + esc(x.name) + '</option>';
  }).join("");
  return card("Каналы связи",
    statusRow("Policy", esc(lk.policy_mode || "AUTO")) +
    statusRow("Active link", esc(lk.active_link || "—")) +
    statusRow("Primary", esc(lk.primary_link || "lora_heltec")) +
    '<div class="form-row"><label>Policy<select id="link-policy-select">' + policyOpts + '</select></label>' +
    '<label>Primary<select id="link-primary-select">' + primaryOpts + '</select></label>' +
    '<label>TX power (dBm)<input id="link-tx-power" type="number" min="2" max="22" value="14"></label></div>' +
    '<div class="btn-row"><button type="button" data-action="links-apply-policy">Apply policy</button><button type="button" data-action="links-apply-config">Apply TX power</button><button type="button" class="secondary" data-action="links-reset">Reset stats</button><button type="button" class="secondary" data-action="links-refresh">Refresh</button></div>' +
    '<table class="data-table"><thead><tr><th>Name</th><th>Avail</th><th>Health</th><th>RSSI/SNR</th><th>Loss</th><th>RTT</th><th>Age</th><th>Pwr</th><th>Note</th><th>Caps</th></tr></thead><tbody>' + linkRows + '</tbody></table>'
  ) + card("LoRa RF (active)",
    statusRow("Частота", esc(l.freq_mhz) + " MHz") +
    statusRow("Bandwidth", esc(l.bandwidth_khz) + " kHz") +
    statusRow("SF / CR", esc(l.spreading_factor) + " / " + esc(l.coding_rate)) +
    statusRow("TX power", esc(l.tx_power_dbm) + " dBm")
  ) + card("Качество канала",
    statusRow("RSSI / SNR", esc(p.rssi_last) + " / " + esc(p.snr_last)) +
    statusRow("Link health", healthBadge(p.link_health_score ?? 0)) +
    statusRow("RX / TX count", esc(l.rx_count ?? p.rx_count) + " / " + esc(l.tx_count ?? p.tx_count)) +
    statusRow("Packet loss", esc((p.packet_loss_percent || 0).toFixed ? p.packet_loss_percent.toFixed(1) : p.packet_loss_percent) + "%")
  ) + card("Действия", '<div class="btn-row"><button type="button" data-action="ping">Ping</button><button type="button" data-action="raw-test">RAW TEST</button></div>') +
    jsonDetails("Links JSON", lk);
}

function renderProtocolTab() {
  const pr = state.protocol || {}, st = pr.state || {};
  return card("Протокол",
    statusRow("Queue", esc(pr.queue_len)) +
    statusRow("Duplicates", esc(pr.duplicate_count ?? st.duplicate_count ?? 0)) +
    statusRow("Oversized drops", esc(st.oversized_drop_count ?? 0)) +
    statusRow("Last RX", esc(st.last_rx_type || "—")) +
    statusRow("Last TX", esc(st.last_tx_type || "—")) +
    statusRow("MC sent (frozen)", esc(st.manual_control_sent_count ?? 0)) +
    statusRow("Stop sent", esc(st.stop_sent_count ?? 0))
  ) + jsonDetails("JSON", pr);
}

function renderRangeTab() {
  const r = state.range || {};
  return '<p class="warn">Дальностный тест — только диагностика связи. Управление лодкой отключено.</p>' +
    card("Range test",
      statusRow("Active", yesNo(r.range_test_active || r.range_test_running)) +
      statusRow("Sent / RX / Lost", esc(r.sent) + " / " + esc(r.received) + " / " + esc(r.lost)) +
      statusRow("Delivery", esc(r.delivery_percent) + "%") +
      statusRow("Link", esc(r.link || "lora_heltec")) +
      statusRow("Link health", healthBadge(r.link_health ?? 0)) +
      statusRow("RSSI / SNR", esc(r.last_rssi) + " / " + esc(r.last_snr)) +
      statusRow("Duration", esc(r.test_duration_sec) + " s") +
      '<div class="btn-row"><button type="button" data-action="range-start">Старт</button><button type="button" class="secondary" data-action="range-stop">Стоп</button><button type="button" class="secondary" data-action="range-reset">Reset</button></div>');
}

function renderDiagTab() {
  const d = state.diag || {}, ui = state.uiDebug || checkDuplicateDomIds();
  const dupWarn = ui.duplicate_dom_id_count > 0 ? '<p class="warn">Duplicate DOM ids: ' + esc((ui.duplicate_dom_ids || []).join(", ")) + '</p>' : '<p class="hint">Duplicate DOM ids: none</p>';
  return card("Система",
    statusRow("Heap", esc(d.free_heap)) +
    statusRow("LoRa OK", yesNo(d.lora_ok)) +
    statusRow("OLED OK", yesNo(d.oled_ok)) +
    statusRow("Queue", esc(d.queue_len)) +
    statusRow("Dedupe", esc(d.duplicate_count))
  ) + renderPultDevBlock() + card("UI self-check", statusRow("duplicate_dom_id_count", esc(ui.duplicate_dom_id_count || 0)) + dupWarn) + jsonDetails("Diag JSON", d);
}

function renderSettingsTab() {
  const m = state.mode || {};
  return card("Режим",
    statusRow("Operation", esc(m.operation_mode_label || m.operation_mode)) +
    statusRow("Gateway", yesNo(m.gateway_enabled)) +
    statusRow("Direct single", '<span class="badge badge-muted">отключён</span>') +
    statusRow("Safe mode", yesNo(m.safe_mode)) +
    '<p class="hint">Режим «Пульт одиночный» временно недоступен (pult_feature_frozen).</p>'
  ) + renderPultDevBlock() + card("Bind (read-only)", statusRow("State", esc((state.bind && state.bind.state) || "—")) + statusRow("Vehicle", esc((state.bind && state.bind.target_vehicle_id) || "—")));
}

function renderRawTab() { return card("RAW", '<div class="btn-row"><button type="button" data-action="raw-test">RAW TEST</button></div>'); }

function renderLogsTab() {
  const logs = (state.logs && state.logs.entries) || [];
  return card("Логи", logs.slice(-40).reverse().map(function(e){ return '<div class="log-line">[' + esc(e.level) + '] ' + esc(e.message) + '</div>'; }).join("") || "—");
}

function renderPolygonTab() {
  return (window.ArgoJoystickPreview && ArgoJoystickPreview.polygonHtml)
    ? ArgoJoystickPreview.polygonHtml()
    : card("Тестовый полигон", "<p class=\"hint\">joystick_preview.js не загружен</p>");
}

function renderJoystickTab() {
  return '<div id="joy-root"></div>';
}

const renderers = {
  main: renderMainTab, polygon: renderPolygonTab, joystick: renderJoystickTab,
  gateway: renderGatewayTab, fleet: renderFleetTab, links: renderLinksTab,
  protocol: renderProtocolTab, range: renderRangeTab, diag: renderDiagTab,
  settings: renderSettingsTab, raw: renderRawTab, logs: renderLogsTab
};

function activateTab(name) {
  currentTab = name;
  document.querySelectorAll(".tab").forEach(function(t) {
    t.classList.toggle("active", t.getAttribute("data-tab") === name);
  });
}

function renderTab() {
  checkDuplicateDomIds();
  if (currentTab !== "joystick" && window.ArgoJoystickPreview) {
    ArgoJoystickPreview.hide();
  }
  if (currentTab === "joystick" && document.getElementById("joy-root") && document.getElementById("joy-conn")) {
    if (window.ArgoJoystickPreview) ArgoJoystickPreview.mount(document.getElementById("joy-root"), toast);
    bindActions();
    return;
  }
  document.getElementById("tab-content").innerHTML = (renderers[currentTab] || function(){ return ""; })();
  if (currentTab === "joystick" && window.ArgoJoystickPreview) {
    ArgoJoystickPreview.mount(document.getElementById("joy-root"), toast);
  }
  bindActions();
}

async function refreshAll() {
  if (currentTab === "joystick") {
    renderTab();
    return;
  }
  state.status = await api("/api/status");
  state.mode = await api("/api/mode");
  state.protocol = await api("/api/protocol");
  state.diag = await api("/api/diag");
  state.logs = await api("/api/logs");
  if (["fleet","settings","main","gateway"].includes(currentTab)) {
    state.fleet = await api("/api/fleet");
    try { state.bind = await api("/api/bind"); } catch (e) { /* optional */ }
  }
  if (currentTab === "gateway" || currentTab === "main") state.nsu = await api("/api/nsu-uplink/status");
  if (currentTab === "links" || currentTab === "main" || currentTab === "gateway") {
    state.links = await api("/api/links");
    if (currentTab !== "gateway") {
      const active = (state.links && state.links.active_link) || "lora_heltec";
      state.linkHistory = await api("/api/links/history?link=" + encodeURIComponent(active));
    }
  }
  if (currentTab === "range") state.range = await api("/api/range-test");
  const fw = document.getElementById("fw-version");
  if (fw) fw.textContent = state.status.firmware_version || "";
  renderTab();
}

function bindActions() {
  document.querySelectorAll("[data-action]").forEach(function(btn) {
    btn.onclick = async function() {
      try {
        const a = btn.getAttribute("data-action");
        if (a === "goto-joystick") { activateTab("joystick"); return refreshAll(); }
        if (a === "ap-toggle") await api(state.status.ap_active ? "/api/ap/off" : "/api/ap/on", { method:"POST" });
        else if (a === "ping") await api("/api/protocol/ping", { method:"POST" });
        else if (a === "raw-test") await api("/api/protocol/raw-test", { method:"POST" });
        else if (a === "range-start") await api("/api/range-test/start", { method:"POST" });
        else if (a === "range-stop") await api("/api/range-test/stop", { method:"POST" });
        else if (a === "range-reset") await api("/api/range-test/reset", { method:"POST" });
        else if (a === "nsu-reset") await api("/api/nsu-uplink/reset-stats", { method:"POST" });
        else if (a === "nsu-test") await api("/api/nsu-uplink/send-test-to-nsu", { method:"POST" });
        else if (a === "links-apply-policy") {
          const mode = document.getElementById("link-policy-select").value;
          const primary = document.getElementById("link-primary-select").value;
          await api("/api/links/policy", { method:"POST", headers:{"Content-Type":"application/json"}, body: JSON.stringify({ mode: mode, primary: primary, backup: "nrf24_stub" }) });
        } else if (a === "links-apply-config") {
          const link = document.getElementById("link-primary-select").value;
          const pwr = parseInt(document.getElementById("link-tx-power").value, 10);
          await api("/api/links/config", { method:"POST", headers:{"Content-Type":"application/json"}, body: JSON.stringify({ link: link, tx_power_dbm: pwr }) });
        } else if (a === "links-reset") await api("/api/links/reset-stats", { method:"POST", headers:{"Content-Type":"application/json"}, body: "{}" });
        else if (a === "links-refresh") { /* refresh */ }
        toast("OK"); await refreshAll();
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
checkDuplicateDomIds();
refreshAll().catch(function(e){ toast(String(e)); });
setInterval(function(){ refreshAll().catch(function(){}); }, 2000);
