/* А.Р.Г.О — Joystick / Xbox Preview + local failover control (TX, NSU offline) */
(function (global) {
  "use strict";

  var SAFETY = "CONTROL_DISABLED_M18";
  var MODE = "preview_only";
  var SEND_INTERVAL_MS = 200;

  var DEFAULT_MAPPING = {
    schema_version: 1,
    mode: MODE,
    control_enabled: false,
    safety_lock: SAFETY,
    controller_type: "xbox",
    source: "heltec_default_mapping",
    mapping: {
      throttle: "right_trigger",
      steering: "left_stick_x",
      arm: "start+a",
      disarm: "back+b",
      deadman: "lb",
      throttle_deadzone: 0.08,
      steering_deadzone: 0.08,
      throttle_inverted: false,
      steering_inverted: false
    }
  };

  var AXIS_OPTS = [
    ["left_stick_x", "Left stick X"],
    ["left_stick_y", "Left stick Y"],
    ["right_stick_x", "Right stick X"],
    ["right_stick_y", "Right stick Y"],
    ["left_trigger", "Left trigger"],
    ["right_trigger", "Right trigger"]
  ];

  var BTN_MAP = {
    a: 0, b: 1, x: 2, y: 3,
    lb: 4, rb: 5,
    back: 8, start: 9,
    ls: 10, rs: 11,
    dpad_up: 12, dpad_down: 13, dpad_left: 14, dpad_right: 15
  };

  var state = {
    mappingDoc: null,
    mapping: null,
    root: null,
    raf: 0,
    visible: false,
    lastUpdate: null,
    layoutWarn: false,
    localStatus: null,
    driveEnabled: false,
    lastSendMs: 0,
    lastStatusPollMs: 0,
    wasDeadman: false,
    toast: function () {}
  };

  function cloneDefault() {
    return JSON.parse(JSON.stringify(DEFAULT_MAPPING));
  }

  function esc(s) {
    return String(s == null ? "" : s)
      .replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
  }

  function applyDeadzone(v, dz) {
    var a = Math.abs(v);
    if (a < dz) return 0;
    var s = (a - dz) / (1 - dz);
    return (v < 0 ? -1 : 1) * Math.max(0, Math.min(1, s));
  }

  function readAxis(pad, name) {
    if (!pad) return 0;
    var axes = pad.axes || [];
    var buttons = pad.buttons || [];
    switch (name) {
      case "left_stick_x": return axes[0] || 0;
      case "left_stick_y": return axes[1] || 0;
      case "right_stick_x": return axes[2] || 0;
      case "right_stick_y": return axes[3] || 0;
      case "left_trigger":
        return buttons[6] ? (buttons[6].value != null ? buttons[6].value : (buttons[6].pressed ? 1 : 0)) : 0;
      case "right_trigger":
        return buttons[7] ? (buttons[7].value != null ? buttons[7].value : (buttons[7].pressed ? 1 : 0)) : 0;
      default: return 0;
    }
  }

  function btnPressed(pad, name) {
    if (!pad) return false;
    var key = String(name || "").toLowerCase();
    var idx = BTN_MAP[key];
    if (idx == null) return false;
    var b = pad.buttons[idx];
    return !!(b && (b.pressed || (b.value || 0) > 0.5));
  }

  function comboActive(pad, combo) {
    var parts = String(combo || "").toLowerCase().split("+").map(function (x) { return x.trim(); }).filter(Boolean);
    if (!parts.length) return false;
    for (var i = 0; i < parts.length; i++) {
      if (!btnPressed(pad, parts[i])) return false;
    }
    return true;
  }

  function buildPreview(pad, mapping) {
    var m = mapping || DEFAULT_MAPPING.mapping;
    var thr = readAxis(pad, m.throttle || "right_trigger");
    var str = readAxis(pad, m.steering || "left_stick_x");
    thr = applyDeadzone(thr, Number(m.throttle_deadzone != null ? m.throttle_deadzone : 0.08));
    str = applyDeadzone(str, Number(m.steering_deadzone != null ? m.steering_deadzone : 0.08));
    if (m.throttle_inverted) thr = -thr;
    if (m.steering_inverted) str = -str;
    return {
      schema_version: 1,
      mode: MODE,
      control_enabled: false,
      safety_lock: SAFETY,
      preview: {
        throttle_preview: thr,
        steering_preview: str,
        arm_preview: comboActive(pad, m.arm || "start+a"),
        disarm_preview: comboActive(pad, m.disarm || "back+b"),
        deadman_active: btnPressed(pad, m.deadman || "lb")
      },
      reason: "Preview only. No command is sent to vehicle."
    };
  }

  function listPads() {
    var pads = navigator.getGamepads ? navigator.getGamepads() : [];
    var out = [];
    for (var i = 0; i < pads.length; i++) {
      if (pads[i]) out.push(pads[i]);
    }
    return out;
  }

  function pickPad() {
    var pads = listPads();
    return pads.length ? pads[0] : null;
  }

  function refreshPadList() {
    var el = state.root && state.root.querySelector("#joy-pad-list");
    if (!el) return;
    var pads = listPads();
    if (!pads.length) {
      el.innerHTML = "<li>Нет подключённых gamepad. Сопрягите Xbox в Windows (Bluetooth или USB), нажмите любую кнопку.</li>";
      return;
    }
    el.innerHTML = pads.map(function (p) {
      return "<li><b>#" + p.index + "</b> " + esc(p.id) + " · axes=" + (p.axes || []).length +
        " buttons=" + (p.buttons || []).length + "</li>";
    }).join("");
  }

  async function pollLocalStatus() {
    try {
      var res = await fetch("/api/argo/local-control/status");
      if (!res.ok) {
        state.localStatus = null;
        updateLocalUi();
        return;
      }
      state.localStatus = await res.json();
    } catch (e) {
      state.localStatus = null;
    }
    updateLocalUi();
  }

  function updateLocalUi() {
    if (!state.root) return;
    var st = state.localStatus;
    var banner = state.root.querySelector("#joy-main-banner");
    var allow = !!(st && st.local_control_allowed);
    setText("loc-nsu", st ? (st.nsu_connected ? "подключена" : "нет") : "—");
    setText("loc-allow", allow ? "да" : "нет");
    setText("loc-target", st && st.target_vehicle_id ? st.target_vehicle_id : "—");
    setText("loc-reason", st && st.reason ? st.reason : "API недоступен (только preview)");
    var box = state.root.querySelector("#joy-local-box");
    if (box) box.classList.toggle("hidden", !st);
    var drive = state.root.querySelector("#joy-drive");
    if (drive) {
      drive.disabled = !allow;
      if (!allow && state.driveEnabled) {
        state.driveEnabled = false;
        drive.checked = false;
        sendStopLocal();
      }
    }
    if (banner) {
      if (allow && state.driveEnabled) {
        banner.textContent = "ЛОКАЛЬНОЕ УПРАВЛЕНИЕ АКТИВНО — НСУ offline, держите Deadman (LB)";
        banner.className = "warn danger-banner joy-drive-on";
      } else if (allow) {
        banner.textContent = "NSU offline — можно включить локальное управление джойстиком (BT/USB через ПК)";
        banner.className = "warn danger-banner";
      } else {
        banner.textContent = "CONTROL_DISABLED M18 / NSU online — локальные команды не отправляются";
        banner.className = "warn danger-banner";
      }
    }
  }

  function toControlUnits(previewVal, isTrigger) {
    var v = Number(previewVal) || 0;
    if (isTrigger && v < 0) v = 0;
    return Math.round(Math.max(-1, Math.min(1, v)) * 1000);
  }

  async function sendLocalControl(thr, str, deadman) {
    var res = await fetch("/api/argo/local-control/send", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ throttle: thr, steering: str, deadman: !!deadman })
    });
    var out = await res.json().catch(function () { return {}; });
    if (!res.ok) throw new Error(out.reason || out.message || ("HTTP " + res.status));
    return out;
  }

  async function sendStopLocal() {
    try {
      await fetch("/api/argo/local-control/stop", { method: "POST" });
    } catch (e) { /* ignore */ }
  }

  function setText(id, text) {
    var el = state.root && state.root.querySelector("#" + id);
    if (el) el.textContent = text;
  }

  function setBar(id, v, bipolar) {
    var el = state.root && state.root.querySelector("#" + id);
    if (!el) return;
    var pct;
    if (bipolar) pct = ((v + 1) / 2) * 100;
    else pct = Math.max(0, Math.min(1, v)) * 100;
    el.style.width = pct.toFixed(1) + "%";
  }

  function setActive(sel, on) {
    var el = state.root && state.root.querySelector(sel);
    if (!el) return;
    el.classList.toggle("joy-active", !!on);
  }

  function moveStick(id, x, y) {
    var el = state.root && state.root.querySelector("#" + id);
    if (!el) return;
    var nx = Math.max(-1, Math.min(1, x));
    var ny = Math.max(-1, Math.min(1, y));
    el.style.transform = "translate(" + (nx * 18).toFixed(1) + "px," + (ny * 18).toFixed(1) + "px)";
  }

  function updateVisual(pad) {
    if (!pad) {
      setText("joy-conn", "не подключён");
      setText("joy-id", "—");
      setText("joy-idx", "—");
      setText("joy-updated", "—");
      return;
    }
    state.lastUpdate = new Date();
    setText("joy-conn", "подключён");
    setText("joy-id", pad.id || "gamepad");
    setText("joy-idx", String(pad.index));
    setText("joy-updated", state.lastUpdate.toLocaleTimeString());

    var lx = pad.axes[0] || 0, ly = pad.axes[1] || 0;
    var rx = pad.axes[2] || 0, ry = pad.axes[3] || 0;
    var lt = readAxis(pad, "left_trigger");
    var rt = readAxis(pad, "right_trigger");

    setText("joy-lx", lx.toFixed(3));
    setText("joy-ly", ly.toFixed(3));
    setText("joy-rx", rx.toFixed(3));
    setText("joy-ry", ry.toFixed(3));
    setText("joy-lt", lt.toFixed(3));
    setText("joy-rt", rt.toFixed(3));
    setBar("bar-lx", lx, true);
    setBar("bar-ly", ly, true);
    setBar("bar-rx", rx, true);
    setBar("bar-ry", ry, true);
    setBar("bar-lt", lt, false);
    setBar("bar-rt", rt, false);
    moveStick("stick-left-dot", lx, ly);
    moveStick("stick-right-dot", rx, ry);

    setActive("#viz-a", btnPressed(pad, "a"));
    setActive("#viz-b", btnPressed(pad, "b"));
    setActive("#viz-x", btnPressed(pad, "x"));
    setActive("#viz-y", btnPressed(pad, "y"));
    setActive("#viz-lb", btnPressed(pad, "lb"));
    setActive("#viz-rb", btnPressed(pad, "rb"));
    setActive("#viz-back", btnPressed(pad, "back"));
    setActive("#viz-start", btnPressed(pad, "start"));
    setActive("#viz-du", btnPressed(pad, "dpad_up"));
    setActive("#viz-dd", btnPressed(pad, "dpad_down"));
    setActive("#viz-dl", btnPressed(pad, "dpad_left"));
    setActive("#viz-dr", btnPressed(pad, "dpad_right"));

    if ((pad.axes || []).length < 4 || (pad.buttons || []).length < 16) {
      if (!state.layoutWarn) {
        state.layoutWarn = true;
        var w = state.root.querySelector("#joy-layout-warn");
        if (w) w.classList.remove("hidden");
      }
    }

    var preview = buildPreview(pad, state.mapping);
    var p = preview.preview;
    setText("prev-thr", p.throttle_preview.toFixed(3));
    setText("prev-str", p.steering_preview.toFixed(3));
    setText("prev-arm", p.arm_preview ? "true" : "false");
    setText("prev-disarm", p.disarm_preview ? "true" : "false");
    setText("prev-dm", p.deadman_active ? "true" : "false");
    refreshPadList();
    maybeSendControl(pad, p);
  }

  function maybeSendControl(pad, p) {
    var st = state.localStatus;
    if (!state.driveEnabled || !st || !st.local_control_allowed) return;
    var now = Date.now();
    if (now - state.lastSendMs < SEND_INTERVAL_MS) return;
    state.lastSendMs = now;
    if (!pad || !p.deadman_active) {
      if (state.wasDeadman) {
        state.wasDeadman = false;
        sendStopLocal();
      }
      return;
    }
    state.wasDeadman = true;
    var thrSrc = (state.mapping && state.mapping.throttle) || "right_trigger";
    var isTrig = thrSrc.indexOf("trigger") >= 0;
    var thr = toControlUnits(p.throttle_preview, isTrig);
    var str = toControlUnits(p.steering_preview, false);
    sendLocalControl(thr, str, true).catch(function (e) {
      state.toast(String(e.message || e));
      state.driveEnabled = false;
      var drive = state.root && state.root.querySelector("#joy-drive");
      if (drive) drive.checked = false;
      updateLocalUi();
    });
  }

  function tick() {
    if (!state.visible) return;
    var now = Date.now();
    if (now - state.lastStatusPollMs > 1000) {
      state.lastStatusPollMs = now;
      pollLocalStatus();
    }
    updateVisual(pickPad());
    state.raf = requestAnimationFrame(tick);
  }

  function mappingFromForm() {
    var doc = state.mappingDoc ? JSON.parse(JSON.stringify(state.mappingDoc)) : cloneDefault();
    doc.schema_version = 1;
    doc.mode = MODE;
    doc.control_enabled = false;
    doc.safety_lock = SAFETY;
    doc.controller_type = "xbox";
    var m = doc.mapping = doc.mapping || {};
    m.throttle = state.root.querySelector("#map-throttle").value;
    m.steering = state.root.querySelector("#map-steering").value;
    m.arm = state.root.querySelector("#map-arm").value.trim() || "start+a";
    m.disarm = state.root.querySelector("#map-disarm").value.trim() || "back+b";
    m.deadman = state.root.querySelector("#map-deadman").value.trim() || "lb";
    m.throttle_deadzone = Number(state.root.querySelector("#map-tdz").value) || 0.08;
    m.steering_deadzone = Number(state.root.querySelector("#map-sdz").value) || 0.08;
    m.throttle_inverted = !!state.root.querySelector("#map-tinv").checked;
    m.steering_inverted = !!state.root.querySelector("#map-sinv").checked;
    return doc;
  }

  function fillForm(doc) {
    state.mappingDoc = doc;
    state.mapping = (doc && doc.mapping) || DEFAULT_MAPPING.mapping;
    var m = state.mapping;
    state.root.querySelector("#map-throttle").value = m.throttle || "right_trigger";
    state.root.querySelector("#map-steering").value = m.steering || "left_stick_x";
    state.root.querySelector("#map-arm").value = m.arm || "start+a";
    state.root.querySelector("#map-disarm").value = m.disarm || "back+b";
    state.root.querySelector("#map-deadman").value = m.deadman || "lb";
    state.root.querySelector("#map-tdz").value = m.throttle_deadzone != null ? m.throttle_deadzone : 0.08;
    state.root.querySelector("#map-sdz").value = m.steering_deadzone != null ? m.steering_deadzone : 0.08;
    state.root.querySelector("#map-tinv").checked = !!m.throttle_inverted;
    state.root.querySelector("#map-sinv").checked = !!m.steering_inverted;
  }

  function axisSelectHtml(id, val) {
    return "<select id=\"" + id + "\">" + AXIS_OPTS.map(function (o) {
      return "<option value=\"" + o[0] + "\"" + (o[0] === val ? " selected" : "") + ">" + o[1] + "</option>";
    }).join("") + "</select>";
  }

  function shellHtml() {
    return (
      "<p id=\"joy-main-banner\" class=\"warn danger-banner\">CONTROL_DISABLED M18 — команды аппарату не отправляются</p>" +
      "<p class=\"hint\">Xbox подключается к ПК оператора (Bluetooth или USB). Браузер читает Gamepad API. " +
      "На ESP32 шлюза Bluetooth-хост не используется. Локальное управление — только если НСУ/станция offline.</p>" +
      "<p id=\"joy-layout-warn\" class=\"warn hidden\">Нестандартный layout осей/кнопок — только preview, управление запрещено.</p>" +
      "<div class=\"card\" id=\"joy-local-box\"><h2>Локальное управление (шлюз без станции)</h2>" +
      "<div class=\"status-row\"><span class=\"label\">НСУ / станция</span><span class=\"value\" id=\"loc-nsu\">—</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">local_control_allowed</span><span class=\"value\" id=\"loc-allow\">—</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">Цель</span><span class=\"value\" id=\"loc-target\">—</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">Статус</span><span class=\"value\" id=\"loc-reason\">—</span></div>" +
      "<label class=\"check\"><input id=\"joy-drive\" type=\"checkbox\"> Включить отправку команд на аппарат</label>" +
      "<p class=\"hint\">Удерживайте Deadman (LB). Отпускание LB = STOP. При появлении НСУ управление гасится автоматически.</p>" +
      "<div class=\"btn-row\"><button type=\"button\" class=\"danger\" id=\"joy-estop\">STOP</button>" +
      "<button type=\"button\" class=\"secondary\" id=\"joy-scan\">Обновить поиск джойстиков</button></div>" +
      "<h3>Найденные gamepad (BT/USB на ПК)</h3><ul id=\"joy-pad-list\" class=\"hint\"></ul>" +
      "</div>" +
      "<div class=\"card\"><h2>Статус</h2>" +
      "<div class=\"status-row\"><span class=\"label\">Джойстик</span><span class=\"value\" id=\"joy-conn\">—</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">id</span><span class=\"value\" id=\"joy-id\">—</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">index</span><span class=\"value\" id=\"joy-idx\">—</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">Обновление</span><span class=\"value\" id=\"joy-updated\">—</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">control_enabled</span><span class=\"value\">false</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">safety_lock</span><span class=\"value\">" + SAFETY + "</span></div>" +
      "</div>" +
      "<div class=\"card\"><h2>Визуализация</h2>" +
      "<div class=\"joy-viz\">" +
      "<img class=\"joy-svg\" src=\"/xbox_controller.svg\" alt=\"Xbox preview\" width=\"320\" height=\"200\">" +
      "<div class=\"joy-btns\">" +
      "<span id=\"viz-a\" class=\"joy-chip\">A</span><span id=\"viz-b\" class=\"joy-chip\">B</span>" +
      "<span id=\"viz-x\" class=\"joy-chip\">X</span><span id=\"viz-y\" class=\"joy-chip\">Y</span>" +
      "<span id=\"viz-lb\" class=\"joy-chip\">LB</span><span id=\"viz-rb\" class=\"joy-chip\">RB</span>" +
      "<span id=\"viz-back\" class=\"joy-chip\">Back</span><span id=\"viz-start\" class=\"joy-chip\">Start</span>" +
      "<span id=\"viz-du\" class=\"joy-chip\">↑</span><span id=\"viz-dd\" class=\"joy-chip\">↓</span>" +
      "<span id=\"viz-dl\" class=\"joy-chip\">←</span><span id=\"viz-dr\" class=\"joy-chip\">→</span>" +
      "</div>" +
      "<div class=\"joy-sticks\">" +
      "<div class=\"joy-stick-pad\"><div id=\"stick-left-dot\" class=\"joy-stick-dot\"></div><span>LS</span></div>" +
      "<div class=\"joy-stick-pad\"><div id=\"stick-right-dot\" class=\"joy-stick-dot\"></div><span>RS</span></div>" +
      "</div></div></div>" +
      "<div class=\"card\"><h2>Оси</h2>" +
      axisRow("LX", "joy-lx", "bar-lx") + axisRow("LY", "joy-ly", "bar-ly") +
      axisRow("RX", "joy-rx", "bar-rx") + axisRow("RY", "joy-ry", "bar-ry") +
      axisRow("LT", "joy-lt", "bar-lt") + axisRow("RT", "joy-rt", "bar-rt") +
      "</div>" +
      "<div class=\"card\"><h2>Mapping (preview_only)</h2>" +
      "<div class=\"form-row\"><label>Газ</label>" + axisSelectHtml("map-throttle", "right_trigger") + "</div>" +
      "<div class=\"form-row\"><label>Руль</label>" + axisSelectHtml("map-steering", "left_stick_x") + "</div>" +
      "<div class=\"form-row\"><label>Arm preview</label><input id=\"map-arm\" type=\"text\" value=\"start+a\"></div>" +
      "<div class=\"form-row\"><label>Disarm preview</label><input id=\"map-disarm\" type=\"text\" value=\"back+b\"></div>" +
      "<div class=\"form-row\"><label>Deadman</label><input id=\"map-deadman\" type=\"text\" value=\"lb\"></div>" +
      "<div class=\"form-row\"><label>throttle deadzone</label><input id=\"map-tdz\" type=\"number\" min=\"0\" max=\"0.95\" step=\"0.01\" value=\"0.08\"></div>" +
      "<div class=\"form-row\"><label>steering deadzone</label><input id=\"map-sdz\" type=\"number\" min=\"0\" max=\"0.95\" step=\"0.01\" value=\"0.08\"></div>" +
      "<label class=\"check\"><input id=\"map-tinv\" type=\"checkbox\"> throttle inverted</label>" +
      "<label class=\"check\"><input id=\"map-sinv\" type=\"checkbox\"> steering inverted</label>" +
      "<div class=\"btn-row\">" +
      "<button type=\"button\" id=\"joy-save\">Сохранить назначение</button>" +
      "<button type=\"button\" class=\"secondary\" id=\"joy-reset\">Сбросить по умолчанию</button>" +
      "<button type=\"button\" class=\"secondary\" id=\"joy-export\">Export JSON</button>" +
      "<button type=\"button\" class=\"secondary\" id=\"joy-import\">Import JSON</button>" +
      "</div>" +
      "<textarea id=\"joy-json\" class=\"mono joy-json\" rows=\"8\" spellcheck=\"false\"></textarea>" +
      "<p class=\"hint\">Сохранение пишет только preview mapping. control_enabled всегда false.</p>" +
      "</div>" +
      "<div class=\"card\"><h2>Preview output</h2>" +
      "<div class=\"status-row\"><span class=\"label\">throttle_preview</span><span class=\"value\" id=\"prev-thr\">0.000</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">steering_preview</span><span class=\"value\" id=\"prev-str\">0.000</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">arm_preview</span><span class=\"value\" id=\"prev-arm\">false</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">disarm_preview</span><span class=\"value\" id=\"prev-disarm\">false</span></div>" +
      "<div class=\"status-row\"><span class=\"label\">deadman_active</span><span class=\"value\" id=\"prev-dm\">false</span></div>" +
      "</div>"
    );
  }

  function axisRow(label, valId, barId) {
    return (
      "<div class=\"joy-axis-row\"><span class=\"label\">" + label + "</span>" +
      "<span class=\"value\" id=\"" + valId + "\">0.000</span>" +
      "<div class=\"joy-bar\"><div id=\"" + barId + "\" class=\"joy-bar-fill\"></div></div></div>"
    );
  }

  async function loadMapping() {
    try {
      var res = await fetch("/api/argo/joystick-mapping");
      var doc = await res.json();
      if (!res.ok) throw new Error(doc.message || "load failed");
      fillForm(doc);
      state.root.querySelector("#joy-json").value = JSON.stringify(doc, null, 2);
      return doc;
    } catch (e) {
      fillForm(cloneDefault());
      throw e;
    }
  }

  async function saveMapping(doc) {
    doc.control_enabled = false;
    doc.mode = MODE;
    doc.safety_lock = SAFETY;
    var res = await fetch("/api/argo/joystick-mapping", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(doc)
    });
    var out = await res.json().catch(function () { return {}; });
    if (!res.ok) {
      var err = new Error(out.reason || out.message || ("HTTP " + res.status));
      err.event = out.event;
      throw err;
    }
    fillForm(out);
    state.root.querySelector("#joy-json").value = JSON.stringify(out, null, 2);
    return out;
  }

  function bindUi(toastFn) {
    var toast = toastFn || function () {};
    state.toast = toast;
    var drive = state.root.querySelector("#joy-drive");
    if (drive) {
      drive.onchange = function () {
        state.driveEnabled = !!drive.checked;
        if (!state.driveEnabled) sendStopLocal();
        updateLocalUi();
        toast(state.driveEnabled ? "Локальное управление включено — держите LB" : "Управление выключено");
      };
    }
    var estop = state.root.querySelector("#joy-estop");
    if (estop) {
      estop.onclick = function () {
        state.driveEnabled = false;
        if (drive) drive.checked = false;
        sendStopLocal();
        updateLocalUi();
        toast("STOP отправлен");
      };
    }
    var scan = state.root.querySelector("#joy-scan");
    if (scan) {
      scan.onclick = function () {
        refreshPadList();
        pollLocalStatus();
        toast("Поиск обновлён — нажмите кнопку на геймпаде");
      };
    }
    state.root.querySelector("#joy-save").onclick = async function () {
      try {
        await saveMapping(mappingFromForm());
        toast("Назначения сохранены. Передача команд аппарату отключена до M19.");
      } catch (e) {
        toast(String(e.message || e));
      }
    };
    state.root.querySelector("#joy-reset").onclick = async function () {
      try {
        await saveMapping(cloneDefault());
        toast("Сброшено к default preview mapping");
      } catch (e) {
        toast(String(e.message || e));
      }
    };
    state.root.querySelector("#joy-export").onclick = function () {
      var doc = mappingFromForm();
      state.root.querySelector("#joy-json").value = JSON.stringify(doc, null, 2);
      toast("Export в поле JSON");
    };
    state.root.querySelector("#joy-import").onclick = async function () {
      try {
        var raw = state.root.querySelector("#joy-json").value;
        var doc = JSON.parse(raw);
        await saveMapping(doc);
        toast("Import OK (preview_only)");
      } catch (e) {
        toast(String(e.message || e));
      }
    };
    ["map-throttle", "map-steering", "map-arm", "map-disarm", "map-deadman", "map-tdz", "map-sdz", "map-tinv", "map-sinv"].forEach(function (id) {
      var el = state.root.querySelector("#" + id);
      if (!el) return;
      el.onchange = el.oninput = function () {
        state.mapping = mappingFromForm().mapping;
      };
    });
  }

  function mount(root, toastFn) {
    if (!root) return;
    if (state.root === root && root.querySelector("#joy-conn")) {
      state.visible = true;
      if (!state.raf) state.raf = requestAnimationFrame(tick);
      return;
    }
    stop();
    state.root = root;
    root.innerHTML = shellHtml();
    state.visible = true;
    bindUi(toastFn);
    loadMapping().catch(function (e) { if (toastFn) toastFn(String(e.message || e)); });
    pollLocalStatus();
    window.addEventListener("gamepadconnected", onPadEvent);
    window.addEventListener("gamepaddisconnected", onPadEvent);
    if (!state.raf) state.raf = requestAnimationFrame(tick);
  }

  function onPadEvent() {
    refreshPadList();
    updateVisual(pickPad());
  }

  function stop() {
    if (state.driveEnabled) {
      state.driveEnabled = false;
      sendStopLocal();
    }
    state.visible = false;
    if (state.raf) {
      cancelAnimationFrame(state.raf);
      state.raf = 0;
    }
  }

  function hide() {
    stop();
  }

  function polygonHtml() {
    return (
      "<p class=\"warn danger-banner\">Preview + локальный failover джойстика на TX при offline НСУ</p>" +
      "<div class=\"card\"><h2>А.Р.Г.О Тестовый полигон</h2>" +
      "<p class=\"hint\">Сопрягите Xbox с ПК (Bluetooth/USB), откройте вкладку Джойстик на шлюзе. " +
      "Пока станция НСУ не подключена — можно управлять аппаратом с deadman LB.</p>" +
      "<div class=\"btn-row\"><button type=\"button\" data-action=\"goto-joystick\">Джойстик / Xbox</button></div>" +
      "<p class=\"hint\">Маршруты: <code>/argo/test-polygon</code>, <code>/argo/joystick</code></p>" +
      "</div>"
    );
  }

  global.ArgoJoystickPreview = {
    mount: mount,
    hide: hide,
    stop: stop,
    polygonHtml: polygonHtml,
    DEFAULT_MAPPING: DEFAULT_MAPPING,
    buildPreview: buildPreview
  };
})(window);
