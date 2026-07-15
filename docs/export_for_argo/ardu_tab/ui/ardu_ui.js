/* А.Р.Г.О. — ARDU (Mission Planner–style) UI for Commander ↔ ArduPilot */
(function (global) {
  "use strict";

  var sub = "radio"; // radio | servo | params | frame
  var liveTimer = null;
  var ardu = { status: null, params: null };
  var radioCal = {
    active: false,
    min: [],
    max: [],
    trim: []
  };
  var expandedGroups = {}; // name -> true
  var paramFilter = "";
  var toastFn = function () {};

  function esc(s) {
    return String(s == null ? "" : s)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;");
  }

  async function api(path, opts) {
    var res = await fetch(path, opts);
    var data = await res.json().catch(function () { return {}; });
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

  function pwmPct(pwm, minP, maxP) {
    var lo = minP || 1000;
    var hi = maxP || 2000;
    var v = Number(pwm) || 0;
    if (v < 800) return 0;
    if (hi <= lo) return 50;
    return Math.max(0, Math.min(100, ((v - lo) / (hi - lo)) * 100));
  }

  function paramVal(id) {
    var list = (ardu.params && ardu.params.params) || [];
    for (var i = 0; i < list.length; ++i) {
      if (list[i].id === id) return list[i].value;
    }
    return null;
  }

  function paramType(id) {
    var list = (ardu.params && ardu.params.params) || [];
    for (var i = 0; i < list.length; ++i) {
      if (list[i].id === id) return list[i].type;
    }
    return 9;
  }

  function rcCh(n) {
    var rc = (ardu.status && ardu.status.rc) || [];
    return Number(rc[n - 1]) || 0;
  }

  function rcMap(axis) {
    var v = paramVal("RCMAP_" + axis);
    if (v == null || v < 1 || v > 16) {
      if (axis === "ROLL") return 1;
      if (axis === "PITCH") return 2;
      if (axis === "THROTTLE") return 3;
      if (axis === "YAW") return 4;
      return 1;
    }
    return Math.round(v);
  }

  function updateCalCapture() {
    if (!radioCal.active) return;
    for (var i = 0; i < 16; ++i) {
      var pwm = rcCh(i + 1);
      if (pwm > 800 && pwm < 2200) {
        if (radioCal.min[i] == null || pwm < radioCal.min[i]) radioCal.min[i] = pwm;
        if (radioCal.max[i] == null || pwm > radioCal.max[i]) radioCal.max[i] = pwm;
        radioCal.trim[i] = pwm;
      }
    }
  }

  function stickH(label, ch) {
    var pwm = rcCh(ch);
    var pct = pwmPct(pwm);
    var rev = Math.round(paramVal("RC" + ch + "_REVERSED") || 0) === 1;
    return (
      '<div class="mp-stick mp-stick-h">' +
      '<div class="mp-stick-head">' +
      '<span>' +
      esc(label) +
      " (rc" +
      ch +
      ") " +
      esc(pwm) +
      "</span>" +
      '<label class="mp-rev"><input type="checkbox" data-rc-rev="' +
      ch +
      '"' +
      (rev ? " checked" : "") +
      " /> Reverse</label>" +
      "</div>" +
      '<div class="mp-bar-h"><div class="mp-bar-fill" style="width:' +
      pct +
      '%"></div></div>' +
      (radioCal.active && radioCal.min[ch - 1] != null
        ? '<div class="ardu-cap">' +
          esc(Math.round(radioCal.min[ch - 1])) +
          " … " +
          esc(Math.round(radioCal.max[ch - 1])) +
          "</div>"
        : "") +
      "</div>"
    );
  }

  function stickV(label, ch, side) {
    var pwm = rcCh(ch);
    var pct = pwmPct(pwm);
    var rev = Math.round(paramVal("RC" + ch + "_REVERSED") || 0) === 1;
    return (
      '<div class="mp-stick mp-stick-v mp-stick-' +
      side +
      '">' +
      '<div class="mp-stick-head">' +
      '<span>' +
      esc(label) +
      " (rc" +
      ch +
      ") " +
      esc(pwm) +
      "</span>" +
      '<label class="mp-rev"><input type="checkbox" data-rc-rev="' +
      ch +
      '"' +
      (rev ? " checked" : "") +
      " /> Reverse</label>" +
      "</div>" +
      '<div class="mp-bar-v"><div class="mp-bar-fill-v" style="height:' +
      pct +
      '%"></div></div>' +
      (radioCal.active && radioCal.min[ch - 1] != null
        ? '<div class="ardu-cap">' +
          esc(Math.round(radioCal.min[ch - 1])) +
          " … " +
          esc(Math.round(radioCal.max[ch - 1])) +
          "</div>"
        : "") +
      "</div>"
    );
  }

  function renderRadio() {
    updateCalCapture();
    var st = ardu.status || {};
    var roll = rcMap("ROLL");
    var pitch = rcMap("PITCH");
    var thr = rcMap("THROTTLE");
    var yaw = rcMap("YAW");

    var html =
      '<div class="ardu-toolbar">' +
      '<button type="button" data-ardu="streams">Start RC streams</button>' +
      '<button type="button" data-ardu="fetch" class="secondary">Refresh RC/RCMAP params</button>' +
      "</div>" +
      statusLine(st) +
      '<p class="hint">Как SETUP → Radio Calibration в Mission Planner. При калибровке двигайте стики и тумблеры до упоров.</p>' +
      '<div class="mp-radio-layout">' +
      '<div class="mp-radio-top">' +
      stickH("Roll", roll) +
      "</div>" +
      '<div class="mp-radio-mid">' +
      stickV("Pitch", pitch, "left") +
      '<div class="mp-radio-extras">';

    for (var ch = 5; ch <= 16; ++ch) {
      var pwm = rcCh(ch);
      html +=
        '<div class="mp-radio-box">' +
        '<div class="mp-radio-box-lab">Radio ' +
        ch +
        " " +
        esc(pwm) +
        "</div>" +
        '<div class="mp-bar-h mp-bar-small"><div class="mp-bar-fill" style="width:' +
        pwmPct(pwm) +
        '%"></div></div>' +
        "</div>";
    }

    html +=
      "</div>" +
      stickV("Throttle", thr, "right") +
      "</div>" +
      '<div class="mp-radio-bottom">' +
      stickH("Yaw", yaw) +
      "</div>" +
      '<div class="mp-radio-actions">' +
      '<button type="button" class="mp-btn-green" data-ardu="cal-toggle">' +
      (radioCal.active ? "Click when Done" : "Calibrate Radio") +
      "</button>" +
      (hasCalData()
        ? '<button type="button" data-ardu="cal-apply">Save RC min/max/trim</button>'
        : "") +
      "</div>" +
      (radioCal.active
        ? '<p class="warn">Capturing ends… move all sticks &amp; switches, then Click when Done → Save.</p>'
        : "") +
      "</div>";
    return html;
  }

  function hasCalData() {
    for (var i = 0; i < 16; ++i) {
      if (radioCal.min[i] != null && radioCal.max[i] != null && radioCal.max[i] - radioCal.min[i] >= 100)
        return true;
    }
    return false;
  }

  var SERVO_FUNCTIONS = [
    [0, "Disabled"],
    [1, "RCPassThru"],
    [4, "Aileron"],
    [19, "Elevator"],
    [21, "Rudder"],
    [26, "GroundSteering"],
    [33, "Motor1"],
    [34, "Motor2"],
    [51, "RCIN1"],
    [52, "RCIN2"],
    [53, "RCIN3"],
    [54, "RCIN4"],
    [55, "RCIN5"],
    [56, "RCIN6"],
    [57, "RCIN7"],
    [58, "RCIN8"],
    [70, "Throttle"],
    [73, "ThrottleLeft"],
    [74, "ThrottleRight"],
    [120, "NeoPixel1"],
    [121, "NeoPixel2"]
  ];

  function servoFnOptions(selected) {
    var sel = Math.round(selected == null ? 0 : selected);
    var found = false;
    var html = "";
    SERVO_FUNCTIONS.forEach(function (pair) {
      if (pair[0] === sel) found = true;
      html +=
        '<option value="' +
        pair[0] +
        '"' +
        (pair[0] === sel ? " selected" : "") +
        ">" +
        esc(pair[1]) +
        "</option>";
    });
    if (!found) {
      html =
        '<option value="' +
        sel +
        '" selected>Fn ' +
        sel +
        "</option>" +
        html;
    }
    return html;
  }

  function renderServo() {
    var st = ardu.status || {};
    var servo = st.servo || [];
    var html =
      '<div class="ardu-toolbar">' +
      '<button type="button" data-ardu="streams">Start Servo streams</button>' +
      '<button type="button" data-ardu="fetch" class="secondary">Refresh Params</button>' +
      '<button type="button" data-ardu="save" class="secondary">Write Params</button>' +
      "</div>" +
      statusLine(st) +
      '<p class="hint">Как SETUP → Servo Output в Mission Planner. Function / Reverse / Min / Trim / Max пишутся в SERVOn_*.</p>' +
      '<div class="mp-servo-wrap"><table class="mp-servo-table">' +
      "<thead><tr>" +
      "<th>#</th><th>Position</th><th>Reverse</th><th>Function</th>" +
      "<th>Min</th><th>Trim</th><th>Max</th><th></th>" +
      "</tr></thead><tbody>";

    for (var i = 0; i < 16; ++i) {
      var n = i + 1;
      var pwm = Number(servo[i]) || 0;
      var fn = paramVal("SERVO" + n + "_FUNCTION");
      var rev = Math.round(paramVal("SERVO" + n + "_REVERSED") || 0) === 1;
      var amin = paramVal("SERVO" + n + "_MIN");
      var trim = paramVal("SERVO" + n + "_TRIM");
      var amax = paramVal("SERVO" + n + "_MAX");
      if (amin == null) amin = 1100;
      if (trim == null) trim = 1500;
      if (amax == null) amax = 1900;
      var pct = pwmPct(pwm, amin, amax);

      html +=
        '<tr data-servo-row="' +
        n +
        '">' +
        "<td>" +
        n +
        "</td>" +
        '<td class="mp-servo-pos">' +
        '<div class="mp-servo-pos-val">' +
        esc(pwm) +
        "</div>" +
        '<div class="mp-bar-h"><div class="mp-bar-fill" style="width:' +
        pct +
        '%"></div></div>' +
        "</td>" +
        '<td class="mp-center"><input type="checkbox" data-servo-rev="' +
        n +
        '"' +
        (rev ? " checked" : "") +
        " /></td>" +
        "<td><select data-servo-fn=\"" +
        n +
        '">' +
        servoFnOptions(fn) +
        "</select></td>" +
        '<td><input type="number" min="800" max="2200" step="1" value="' +
        Math.round(amin) +
        '" data-servo-min="' +
        n +
        '" /></td>' +
        '<td><input type="number" min="800" max="2200" step="1" value="' +
        Math.round(trim) +
        '" data-servo-trim="' +
        n +
        '" /></td>' +
        '<td><input type="number" min="800" max="2200" step="1" value="' +
        Math.round(amax) +
        '" data-servo-max="' +
        n +
        '" /></td>' +
        '<td><button type="button" class="secondary" data-ardu="servo-apply" data-servo="' +
        n +
        '">Set</button></td>' +
        "</tr>";
    }

    html += "</tbody></table></div>";
    return html;
  }

  function paramGroupKey(id) {
    var s = String(id || "");
    var i = s.indexOf("_");
    return i > 0 ? s.slice(0, i) : s;
  }

  /** Mission Planner–like order: ARMING, RC, RC1..RC16, RCMAP, SERIAL, SERIAL0.., SERVO, SERVO1.. */
  function groupSortKey(name) {
    var m = String(name).match(/^([A-Z]+)(\d*)$/i);
    if (!m) return "99|" + name;
    var family = m[1].toUpperCase();
    var num = m[2] === "" ? -1 : parseInt(m[2], 10);
    var famOrder = { ARMING: 1, FRAME: 2, RC: 3, RCMAP: 4, SERIAL: 5, SERVO: 6 };
    var fo = famOrder[family] != null ? famOrder[family] : 50;
    // Keep bare RC / SERIAL / SERVO before numbered siblings
    return (
      String(fo).padStart(2, "0") +
      "|" +
      family +
      "|" +
      String(num + 1).padStart(3, "0")
    );
  }

  function buildParamTree(list) {
    var map = {};
    (list || []).forEach(function (p) {
      var g = paramGroupKey(p.id);
      if (!map[g]) map[g] = [];
      map[g].push(p);
    });
    Object.keys(map).forEach(function (g) {
      map[g].sort(function (a, b) {
        return String(a.id).localeCompare(String(b.id), "en", { numeric: true });
      });
    });
    return Object.keys(map)
      .sort(function (a, b) {
        return groupSortKey(a).localeCompare(groupSortKey(b));
      })
      .map(function (g) {
        return { name: g, params: map[g] };
      });
  }

  function renderParamRow(p) {
    return (
      '<div class="ardu-param-row">' +
      '<span class="ardu-param-id">' +
      esc(p.id) +
      "</span>" +
      '<input type="number" step="any" value="' +
      esc(p.value) +
      '" data-param-id="' +
      esc(p.id) +
      '" data-param-type="' +
      esc(p.type) +
      '" />' +
      '<button type="button" class="secondary" data-ardu="param-set" data-param-id="' +
      esc(p.id) +
      '">Set</button>' +
      "</div>"
    );
  }

  function renderParams() {
    var st = ardu.status || {};
    var list = (ardu.params && ardu.params.params) || [];
    if (paramFilter) {
      var q = paramFilter.toLowerCase();
      list = list.filter(function (p) {
        return String(p.id).toLowerCase().indexOf(q) >= 0;
      });
    }
    var tree = buildParamTree(list);

    var html =
      '<div class="ardu-toolbar">' +
      '<button type="button" data-ardu="fetch">Refresh Params</button>' +
      '<button type="button" data-ardu="save" class="secondary">Write Params</button>' +
      '<button type="button" data-ardu="expand-all" class="secondary">Expand all</button>' +
      '<button type="button" data-ardu="collapse-all" class="secondary">Collapse all</button>' +
      "</div>" +
      statusLine(st) +
      '<div class="ardu-search-row">' +
      '<input type="search" id="ardu-param-search" placeholder="Search…" value="' +
      esc(paramFilter) +
      '" />' +
      "</div>" +
      '<p class="hint">Как Full Parameter List в Mission Planner: группы с «+ / −». Scope: ARMING, FRAME, RC/RC1–16, RCMAP, SERIAL/SERIAL0–6, SERVO/SERVO1–16.</p>';

    if (st.params_fetch_active) {
      html +=
        '<p class="warn">Загрузка параметров… stored ' +
        esc(st.params_stored) +
        " / FC seen " +
        esc(st.params_fc_seen) +
        " / total " +
        esc(st.params_fc_total) +
        "</p>";
    }

    html += '<div class="ardu-param-tree">';
    if (!tree.length) {
      html += '<p class="empty-state">Нет параметров. Нажмите Refresh Params (нужен connected FC).</p>';
    } else {
      tree.forEach(function (g) {
        var open = !!expandedGroups[g.name] || !!paramFilter;
        html +=
          '<div class="ardu-tree-group' +
          (open ? " open" : "") +
          '" data-group="' +
          esc(g.name) +
          '">' +
          '<button type="button" class="ardu-tree-toggle" data-ardu-toggle="' +
          esc(g.name) +
          '" aria-expanded="' +
          (open ? "true" : "false") +
          '">' +
          '<span class="ardu-plus">' +
          (open ? "−" : "+") +
          "</span>" +
          '<span class="ardu-tree-name">' +
          esc(g.name) +
          "</span>" +
          '<span class="ardu-tree-count">' +
          g.params.length +
          "</span>" +
          "</button>" +
          '<div class="ardu-tree-children"' +
          (open ? "" : ' hidden') +
          ">";
        g.params.forEach(function (p) {
          html += renderParamRow(p);
        });
        html += "</div></div>";
      });
    }
    html += "</div>";
    return html;
  }

  function statusLine(st) {
    return (
      '<div class="ardu-status">' +
      "FC: " +
      (st.fc_connected ? "online" : "offline") +
      " · params " +
      esc(st.params_stored || 0) +
      " · RC age " +
      esc(st.rc_age_ms || "—") +
      " ms · Servo age " +
      esc(st.servo_age_ms || "—") +
      " ms" +
      "</div>"
    );
  }

  function renderFrame() {
    var st = ardu.status || {};
    var cls = paramVal("FRAME_CLASS");
    var typ = paramVal("FRAME_TYPE");
    var clsN = cls == null ? null : Math.round(cls);
    var typN = typ == null ? null : Math.round(typ);

    var classes = [
      [0, "Undefined"],
      [1, "Rover"],
      [2, "Boat"],
      [3, "BalanceBot"]
    ];
    var types = [
      [0, "Undefined / Default"],
      [1, "Omni3"],
      [2, "OmniX"],
      [3, "OmniPlus"]
    ];

    function cards(name, list, current) {
      var h = '<div class="mp-frame-grid">';
      list.forEach(function (pair) {
        var on = current === pair[0];
        h +=
          '<button type="button" class="mp-frame-card' +
          (on ? " active" : "") +
          '" data-ardu="frame-set" data-frame-param="' +
          name +
          '" data-frame-value="' +
          pair[0] +
          '">' +
          '<div class="mp-frame-val">' +
          pair[0] +
          "</div>" +
          '<div class="mp-frame-lab">' +
          esc(pair[1]) +
          "</div>" +
          "</button>";
      });
      h += "</div>";
      return h;
    }

    return (
      '<div class="ardu-toolbar">' +
      '<button type="button" data-ardu="frame-read">Read FRAME_*</button>' +
      '<button type="button" data-ardu="fetch" class="secondary">Refresh all params</button>' +
      '<button type="button" data-ardu="save" class="secondary">Write Params</button>' +
      "</div>" +
      statusLine(st) +
      '<p class="hint">SETUP → Frame Type (Rover): FRAME_CLASS / FRAME_TYPE. Для лодки обычно <b>FRAME_CLASS = 2 (Boat)</b>.</p>' +
      '<div class="card mp-frame-section"><h3>FRAME_CLASS' +
      (clsN != null ? " = " + clsN : " — not loaded") +
      "</h3>" +
      cards("FRAME_CLASS", classes, clsN) +
      "</div>" +
      '<div class="card mp-frame-section"><h3>FRAME_TYPE' +
      (typN != null ? " = " + typN : " — not loaded") +
      "</h3>" +
      cards("FRAME_TYPE", types, typN) +
      '<p class="hint">FRAME_TYPE учитывается для Rover/Boat; для BalanceBot обычно игнорируется.</p>' +
      "</div>"
    );
  }

  function html() {
    var subs =
      '<div class="ardu-subtabs">' +
      '<button type="button" class="ardu-sub' +
      (sub === "radio" ? " active" : "") +
      '" data-ardu-sub="radio">Radio Calibration</button>' +
      '<button type="button" class="ardu-sub' +
      (sub === "servo" ? " active" : "") +
      '" data-ardu-sub="servo">Servo Output</button>' +
      '<button type="button" class="ardu-sub' +
      (sub === "frame" ? " active" : "") +
      '" data-ardu-sub="frame">Frame Class</button>' +
      '<button type="button" class="ardu-sub' +
      (sub === "params" ? " active" : "") +
      '" data-ardu-sub="params">Parameters</button>' +
      "</div>";

    var body = "";
    if (sub === "radio") body = renderRadio();
    else if (sub === "servo") body = renderServo();
    else if (sub === "frame") body = renderFrame();
    else body = renderParams();

    return (
      '<div class="card"><h2>ARDU — ArduPilot setup</h2>' +
      '<p class="hint">Настройка без ПК: Wi‑Fi телефона → Commander → MAVLink → FC. Те же группы, что в Mission Planner.</p>' +
      subs +
      body +
      "</div>"
    );
  }

  async function refreshStatus() {
    ardu.status = await api("/api/ardu/status");
  }

  async function refreshParams() {
    ardu.params = await api("/api/ardu/params?group=all");
  }

  async function refreshAllArdu() {
    await refreshStatus();
    if (sub === "params" || sub === "servo" || sub === "radio" || sub === "frame") {
      await refreshParams();
    }
  }

  function bind(root) {
    root.querySelectorAll("[data-ardu-sub]").forEach(function (btn) {
      btn.onclick = function () {
        sub = btn.getAttribute("data-ardu-sub");
        mount(root, toastFn);
      };
    });

    root.querySelectorAll("[data-ardu-toggle]").forEach(function (btn) {
      btn.onclick = function (ev) {
        ev.preventDefault();
        var name = btn.getAttribute("data-ardu-toggle");
        expandedGroups[name] = !expandedGroups[name];
        var group = root.querySelector('.ardu-tree-group[data-group="' + name + '"]');
        if (!group) return;
        var kids = group.querySelector(".ardu-tree-children");
        var plus = btn.querySelector(".ardu-plus");
        var open = !!expandedGroups[name];
        group.classList.toggle("open", open);
        btn.setAttribute("aria-expanded", open ? "true" : "false");
        if (plus) plus.textContent = open ? "−" : "+";
        if (kids) {
          if (open) kids.removeAttribute("hidden");
          else kids.setAttribute("hidden", "");
        }
      };
    });

    var search = root.querySelector("#ardu-param-search");
    if (search) {
      search.oninput = function () {
        paramFilter = search.value || "";
        var keep = search.selectionStart;
        root.innerHTML = html();
        bind(root);
        var again = root.querySelector("#ardu-param-search");
        if (again) {
          again.focus();
          try {
            again.setSelectionRange(keep, keep);
          } catch (e) {}
        }
      };
    }

    async function setParamId(id, value) {
      await apiPost("/api/ardu/params/set", {
        id: id,
        value: value,
        type: paramType(id)
      });
    }

    root.querySelectorAll("[data-rc-rev]").forEach(function (el) {
      el.onchange = async function () {
        try {
          var ch = el.getAttribute("data-rc-rev");
          await setParamId("RC" + ch + "_REVERSED", el.checked ? 1 : 0);
          toastFn("RC" + ch + "_REVERSED");
          await refreshParams();
        } catch (e) {
          toastFn(String(e.message || e));
        }
      };
    });

    root.querySelectorAll("[data-servo-rev]").forEach(function (el) {
      el.onchange = async function () {
        try {
          var n = el.getAttribute("data-servo-rev");
          await setParamId("SERVO" + n + "_REVERSED", el.checked ? 1 : 0);
          toastFn("SERVO" + n + "_REVERSED");
          await refreshParams();
        } catch (e) {
          toastFn(String(e.message || e));
        }
      };
    });

    root.querySelectorAll("[data-ardu]").forEach(function (btn) {
      btn.onclick = async function () {
        try {
          var a = btn.getAttribute("data-ardu");
          if (a === "streams") {
            await apiPost("/api/ardu/streams/start", {});
            toastFn("Streams requested");
          } else if (a === "fetch") {
            await apiPost("/api/ardu/params/fetch", {});
            toastFn("Param fetch started — wait ~10–30s");
          } else if (a === "save") {
            if (!confirm("Write parameters to FC EEPROM? (Mission Planner: Write Params)")) return;
            await apiPost("/api/ardu/params/save", { confirm: "SAVE_PARAMS" });
            toastFn("Save requested");
          } else if (a === "expand-all") {
            var list = (ardu.params && ardu.params.params) || [];
            buildParamTree(list).forEach(function (g) {
              expandedGroups[g.name] = true;
            });
            root.innerHTML = html();
            bind(root);
            return;
          } else if (a === "collapse-all") {
            expandedGroups = {};
            root.innerHTML = html();
            bind(root);
            return;
          } else if (a === "frame-read") {
            await apiPost("/api/ardu/params/read", { id: "FRAME_CLASS" });
            await apiPost("/api/ardu/params/read", { id: "FRAME_TYPE" });
            await new Promise(function (r) {
              setTimeout(r, 400);
            });
            toastFn("FRAME_* requested");
          } else if (a === "frame-set") {
            var fp = btn.getAttribute("data-frame-param");
            var fv = parseFloat(btn.getAttribute("data-frame-value"));
            await setParamId(fp, fv);
            toastFn(fp + " = " + fv);
          } else if (a === "cal-toggle") {
            if (!radioCal.active) {
              radioCal.active = true;
              radioCal.min = [];
              radioCal.max = [];
              radioCal.trim = [];
              toastFn("Move sticks to extremes, then Click when Done");
            } else {
              radioCal.active = false;
              toastFn("Capture done — press Save RC min/max/trim");
            }
          } else if (a === "cal-apply") {
            var channels = [];
            for (var i = 0; i < 16; ++i) {
              if (radioCal.min[i] == null || radioCal.max[i] == null) continue;
              if (radioCal.max[i] - radioCal.min[i] < 100) continue;
              channels.push({
                ch: i + 1,
                min: Math.round(radioCal.min[i]),
                max: Math.round(radioCal.max[i]),
                trim: Math.round(radioCal.trim[i] || (radioCal.min[i] + radioCal.max[i]) / 2)
              });
            }
            if (!channels.length) throw new Error("No calibrated channels — capture first");
            if (!confirm("Write RC min/max/trim for " + channels.length + " channels?")) return;
            await apiPost("/api/ardu/radio/apply", { channels: channels });
            toastFn("RC calibration written — Write Params to EEPROM");
          } else if (a === "param-set") {
            var id = btn.getAttribute("data-param-id");
            var input = root.querySelector('input[data-param-id="' + id + '"]');
            if (!input) return;
            await setParamId(id, parseFloat(input.value));
            toastFn("Set " + id);
          } else if (a === "servo-apply") {
            var sn = btn.getAttribute("data-servo");
            var row = root.querySelector('[data-servo-row="' + sn + '"]');
            if (!row) return;
            var fnEl = row.querySelector("[data-servo-fn]");
            var minEl = row.querySelector("[data-servo-min]");
            var trimEl = row.querySelector("[data-servo-trim]");
            var maxEl = row.querySelector("[data-servo-max]");
            await setParamId("SERVO" + sn + "_FUNCTION", parseFloat(fnEl.value));
            await setParamId("SERVO" + sn + "_MIN", parseFloat(minEl.value));
            await setParamId("SERVO" + sn + "_TRIM", parseFloat(trimEl.value));
            await setParamId("SERVO" + sn + "_MAX", parseFloat(maxEl.value));
            toastFn("SERVO" + sn + " updated");
          }
          await refreshAllArdu();
          root.innerHTML = html();
          bind(root);
        } catch (e) {
          toastFn(String(e.message || e));
        }
      };
    });
  }

  function stopLive() {
    if (liveTimer) {
      clearInterval(liveTimer);
      liveTimer = null;
    }
  }

  function startLive(root) {
    stopLive();
    liveTimer = setInterval(async function () {
      if (!root.isConnected) {
        stopLive();
        return;
      }
      try {
        await refreshStatus();
        if (sub === "params" && ardu.status && ardu.status.params_fetch_active) {
          await refreshParams();
          root.innerHTML = html();
          bind(root);
          return;
        }
        if (sub === "radio") {
          updateCalCapture();
          var keepScroll = root.parentElement ? root.parentElement.scrollTop : 0;
          root.innerHTML = html();
          bind(root);
          if (root.parentElement) root.parentElement.scrollTop = keepScroll;
        } else if (sub === "servo") {
          var ae = document.activeElement;
          if (ae && root.contains(ae) && (ae.tagName === "INPUT" || ae.tagName === "SELECT")) {
            // Update only live position cells
            var servo = (ardu.status && ardu.status.servo) || [];
            for (var i = 0; i < 16; ++i) {
              var row = root.querySelector('[data-servo-row="' + (i + 1) + '"]');
              if (!row) continue;
              var pwm = Number(servo[i]) || 0;
              var val = row.querySelector(".mp-servo-pos-val");
              var fill = row.querySelector(".mp-bar-fill");
              if (val) val.textContent = String(pwm);
              if (fill) fill.style.width = pwmPct(pwm) + "%";
            }
          } else {
            var scr = root.parentElement ? root.parentElement.scrollTop : 0;
            root.innerHTML = html();
            bind(root);
            if (root.parentElement) root.parentElement.scrollTop = scr;
          }
        }
      } catch (e) { /* ignore poll errors */ }
    }, 400);
  }

  async function mount(root, toast) {
    toastFn = toast || toastFn;
    root.innerHTML = '<div class="card"><p class="hint">Loading ARDU…</p></div>';
    try {
      await refreshAllArdu();
      root.innerHTML = html();
      bind(root);
      startLive(root);
    } catch (e) {
      root.innerHTML =
        '<div class="card"><h2>ARDU</h2><p class="warn">' + esc(e.message || e) + "</p></div>";
    }
  }

  function hide() {
    stopLive();
  }

  global.ArgoArduUi = {
    mount: mount,
    hide: hide,
    htmlShell: function () {
      return '<div id="ardu-root"></div>';
    }
  };
})(window);
