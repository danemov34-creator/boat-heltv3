#include "web_server.h"

#include <Arduino.h>
#include <LittleFS.h>

#include "app.h"
#include "tlm_ratio.h"



WebServerManager::WebServerManager() : server_(80) {}



bool WebServerManager::begin(App* app) {

  app_ = app;

  if (!LittleFS.begin(true)) {

    app_->logger().error("web", "LittleFS mount failed");

    return false;

  }

  argo_joy_.begin();

  registerRoutes();

  server_.begin();

  running_ = true;

  app_->logger().info("web", "Web server :80");

  return true;

}



void WebServerManager::stop() {

  if (!running_) return;

  server_.stop();

  running_ = false;

}



void WebServerManager::loop() {

  if (running_) server_.handleClient();

}



void WebServerManager::sendJson(const int code, JsonDocument& doc) {

  String body;

  serializeJson(doc, body);

  server_.send(code, "application/json", body);

}



void WebServerManager::sendOk(const char* message) {

  JsonDocument doc;

  doc["status"] = message;

  sendJson(200, doc);

}



void WebServerManager::sendError(const int code, const char* message) {

  JsonDocument doc;

  doc["status"] = "error";

  doc["message"] = message;

  sendJson(code, doc);

}



bool WebServerManager::parseBody(JsonDocument& doc) {

  if (!server_.hasArg("plain")) return false;

  return !deserializeJson(doc, server_.arg("plain"));

}



String WebServerManager::contentTypeFor(const String& path) const {

  if (path.endsWith(".html")) return "text/html";

  if (path.endsWith(".css")) return "text/css";

  if (path.endsWith(".js")) return "application/javascript";

  if (path.endsWith(".svg")) return "image/svg+xml";

  if (path.endsWith(".json")) return "application/json";

  return "text/plain";

}



bool WebServerManager::serveStaticFile(const String& uri, const bool noCache) {

  String path = uri;

  if (path == "/") path = "/index.html";

  if (!LittleFS.exists(path)) return false;

  File file = LittleFS.open(path, "r");

  if (!file) return false;

  if (noCache) {

    server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");

    server_.sendHeader("Pragma", "no-cache");

  }

  server_.streamFile(file, contentTypeFor(path));

  file.close();

  return true;

}



void WebServerManager::handleApOn() {

  if (!app_->startAccessPoint()) sendError(500, "ap start failed");

  else sendOk("ap started");

}



void WebServerManager::handleApOff() {

  sendOk("ap stopping");

  delay(120);

  app_->stopAccessPoint();

}



void WebServerManager::registerCommonRoutes() {

  server_.on("/", HTTP_GET, [this]() {

    if (!serveStaticFile("/", true)) sendError(404, "index.html not found");

  });

  server_.on("/index.html", HTTP_GET, [this]() {

    if (!serveStaticFile("/index.html", true)) sendError(404, "index.html not found");

  });

  server_.on("/style.css", HTTP_GET, [this]() { serveStaticFile("/style.css", true); });

  server_.on("/app.js", HTTP_GET, [this]() { serveStaticFile("/app.js", true); });
  server_.on("/ardu_ui.js", HTTP_GET, [this]() { serveStaticFile("/ardu_ui.js", true); });
  server_.on("/joystick_preview.js", HTTP_GET, [this]() {
    serveStaticFile("/joystick_preview.js", true);
  });

  server_.on("/xbox_controller.svg", HTTP_GET, [this]() {
    serveStaticFile("/xbox_controller.svg", true);
  });

  registerArgoJoystickRoutes();

  server_.on("/api/status", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getSystemStatusJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/passport", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getPassportJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/passport/config", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getPassportConfigJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/passport/config", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid_json");
      return;
    }
    String error;
    if (!app_->setPassportConfigFromJson(body, error)) {
      sendError(400, error.c_str());
      return;
    }
    JsonDocument doc;
    app_->getPassportConfigJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/identity", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getIdentityJson(doc);
    sendJson(200, doc);
  });



  server_.on("/api/protocol", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getProtocolJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/diag", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getDiagJson(doc);

    sendJson(200, doc);

  });

  server_.on("/api/blocks-diag", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getBlocksDiagJson(doc);
    sendJson(200, doc);
  });



  server_.on("/api/logs", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->logger().getJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/ap/start", HTTP_POST, [this]() { handleApOn(); });

  server_.on("/api/ap/stop", HTTP_POST, [this]() { handleApOff(); });

  server_.on("/api/ap/on", HTTP_POST, [this]() { handleApOn(); });

  server_.on("/api/ap/off", HTTP_POST, [this]() { handleApOff(); });



  server_.on("/api/ap/auto-stop", HTTP_POST, [this]() {

    JsonDocument body;

    if (!parseBody(body)) {

      sendError(400, "invalid json");

      return;

    }

    const long timeout_ms = body["timeout_ms"] | -1;

    if (timeout_ms < 0) {

      sendError(400, "timeout_ms required");

      return;

    }

    app_->setAccessPointAutoStopTimeoutMs(static_cast<unsigned long>(timeout_ms));

    JsonDocument out;

    out["ok"] = true;

    sendJson(200, out);

  });



  server_.on("/api/protocol/raw-test", HTTP_POST, [this]() {

    String err;

    if (!app_->sendRawTest(err)) sendError(500, err.c_str());

    else sendOk("raw test sent");

  });



  server_.on("/api/protocol/reset-stats", HTTP_POST, [this]() {

    app_->resetProtocolStats();

    sendOk("stats reset");

  });



  server_.on("/api/link-history", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getLinkHistoryJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/fc/status", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getFcStatusJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/fc/reset-stats", HTTP_POST, [this]() {
    app_->resetFcStats();
    sendOk("fc stats reset");
  });

  server_.on("/api/ardu/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getArduStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/ardu/params", HTTP_GET, [this]() {
    JsonDocument doc;
    const String group = server_.hasArg("group") ? server_.arg("group") : "all";
    app_->getArduParamsJson(doc, group.c_str());
    sendJson(200, doc);
  });

  server_.on("/api/ardu/params/fetch", HTTP_POST, [this]() {
    String err;
    JsonDocument out;
    const bool ok = app_->arduFetchParams(err);
    out["ok"] = ok;
    if (!ok) out["reason"] = err;
    app_->getArduStatusJson(out);
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/ardu/params/read", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "bad json");
      return;
    }
    String err;
    const char* id = body["id"] | "";
    JsonDocument out;
    const bool ok = app_->arduRequestParam(id, err);
    out["ok"] = ok;
    if (!ok) out["reason"] = err;
    else out["id"] = id;
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/ardu/params/set", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "bad json");
      return;
    }
    String err;
    const char* id = body["id"] | body["param_name"] | "";
    const float value = body["value"] | body["new_value"] | 0.0f;
    const int type = body["type"] | 9;
    const bool bench = body["bench_mode"] | false;
    const bool confirmed = body["operator_confirmed"] | false;
    const char* safety = body["safety_class"] | "safe_config";
    float readback = value;
    JsonDocument out;
    const bool ok =
        app_->arduSetParamGuarded(id, value, type, bench, confirmed, safety, err, &readback);
    out["ok"] = ok;
    out["accepted"] = ok;
    out["t"] = "ardu_param_set_ack";
    out["param_name"] = id;
    out["new_value"] = value;
    out["readback_value"] = readback;
    out["verify_passed"] = ok;
    if (!ok) {
      out["reason"] = err;
      out["rejected_reason"] = err;
    } else {
      out["id"] = id;
      out["value"] = value;
    }
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/ardu/params/save", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "bad json");
      return;
    }
    String err;
    JsonDocument out;
    const bool ok = app_->arduSaveParams(body["confirm"] | "", err);
    out["ok"] = ok;
    if (!ok) out["reason"] = err;
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/ardu/streams/start", HTTP_POST, [this]() {
    String err;
    JsonDocument out;
    const bool ok = app_->arduStartStreams(err);
    out["ok"] = ok;
    if (!ok) out["reason"] = err;
    app_->getArduStatusJson(out);
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/ardu/radio/apply", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "bad json");
      return;
    }
    String err;
    JsonDocument out;
    const bool ok = app_->arduApplyRadioCalibration(body, err);
    out["ok"] = ok;
    if (!ok) out["reason"] = err;
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/ardu/servo/set", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "bad json");
      return;
    }
    String err;
    JsonDocument out;
    const bool ok = app_->arduSetServoPwm(static_cast<uint8_t>(body["servo"] | 1),
                                          static_cast<uint16_t>(body["pwm"] | 1500),
                                          body["confirm"] | "", err);
    out["ok"] = ok;
    if (!ok) out["reason"] = err;
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/nav/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getNavStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/nav/tlm-ratio", HTTP_POST, [this]() {
    if (!server_.hasArg("plain")) {
      server_.send(400, "application/json", "{\"ok\":false,\"error\":\"body required\"}");
      return;
    }
    JsonDocument body;
    if (deserializeJson(body, server_.arg("plain"))) {
      server_.send(400, "application/json", "{\"ok\":false,\"error\":\"bad json\"}");
      return;
    }
    String error;
    if (!app_->setTlmRatioFromJson(body, error)) {
      JsonDocument err;
      err["ok"] = false;
      err["error"] = error;
      sendJson(400, err);
      return;
    }
    JsonDocument ok;
    ok["ok"] = true;
    ok["tlm_ratio"] = tlmRatioIdToString(app_->tlmRatioId());
    ok["tlm_ratio_denom"] = app_->tlmRatioDenom();
    sendJson(200, ok);
  });

  server_.on("/api/nav/reset-stats", HTTP_POST, [this]() {
    app_->resetNavStats();
    sendOk("nav stats reset");
  });

  server_.on("/api/vesc/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getVescStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/vesc/reset-stats", HTTP_POST, [this]() {
    app_->resetVescStats();
    sendOk("vesc stats reset");
  });

  server_.on("/api/bench/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getBenchStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/bench/rudder-test", HTTP_POST, [this]() {
    JsonDocument body;
    if (deserializeJson(body, server_.arg("plain"))) {
      sendError(400, "bad json");
      return;
    }
    String err;
    const bool ok = app_->benchRudderTest(
        static_cast<uint8_t>(body["servo"] | 1),
        static_cast<uint16_t>(body["pwm"] | 1500),
        static_cast<uint32_t>(body["duration_ms"] | 1000),
        body["confirm"] | "",
        err);
    JsonDocument out;
    out["ok"] = ok;
    if (!ok) out["reason"] = err;
    app_->getBenchStatusJson(out);
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/bench/motor-test", HTTP_POST, [this]() {
    JsonDocument body;
    if (deserializeJson(body, server_.arg("plain"))) {
      sendError(400, "bad json");
      return;
    }
    String err;
    const bool ok = app_->benchMotorTest(
        static_cast<uint8_t>(body["motor"] | 1),
        static_cast<uint8_t>(body["throttle_percent"] | 5),
        static_cast<uint32_t>(body["duration_ms"] | 1000),
        body["confirm"] | "",
        err);
    JsonDocument out;
    out["ok"] = ok;
    if (!ok) out["reason"] = err;
    if (err == "autopilot_denied" || err.indexOf("denied") >= 0) {
      out["reason"] = "autopilot_denied";
    }
    app_->getBenchStatusJson(out);
    sendJson(ok ? 200 : 400, out);
  });

  server_.on("/api/bench/kill", HTTP_POST, [this]() {
    String err;
    const bool ok = app_->benchKill(err);
    JsonDocument out;
    out["ok"] = ok;
    if (err.length()) out["reason"] = err;
    app_->getBenchStatusJson(out);
    sendJson(200, out);
  });

  server_.on("/api/control/inventory", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getControlInventoryJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/control/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getControlStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/bind", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getBindJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/unbind", HTTP_POST, [this]() {
    app_->unbindLocal();
    JsonDocument out;
    out["ok"] = true;
    out["local_only"] = true;
    app_->getBindJson(out);
    sendJson(200, out);
  });

  server_.on("/api/manual-control", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getManualControlJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/radio", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getRadioJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/radio-protocol/send-test-heartbeat", HTTP_POST, [this]() {

    app_->sendTestHeartbeat();

    sendOk("sent");

  });



  server_.on("/api/leds", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->indicators().getStatusJson(doc);

    sendJson(200, doc);

  });

}



void WebServerManager::registerArgoJoystickRoutes() {
  auto serveIndex = [this]() {
    if (!serveStaticFile("/index.html", true)) sendError(404, "index.html not found");
  };

  server_.on("/argo/joystick", HTTP_GET, serveIndex);
  server_.on("/argo/test-polygon", HTTP_GET, serveIndex);

  server_.on("/api/argo/joystick-mapping", HTTP_GET, [this]() {
    JsonDocument doc;
    argo_joy_.getMapping(doc);
    sendJson(200, doc);
  });

  server_.on("/api/argo/joystick-mapping", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    JsonDocument out;
    const int code = argo_joy_.putMapping(body, out);
    sendJson(code, out);
  });

  server_.on("/api/argo/status", HTTP_GET, [this]() {
    JsonDocument doc;
    argo_joy_.getStatus(doc);
    sendJson(200, doc);
  });

  // Explicit rejects for forbidden control endpoints (M18).
  auto rejectControl = [this]() {
    argo_joy_.logBlocked("forbidden_endpoint");
    JsonDocument out;
    out["ok"] = false;
    out["event"] = "JoystickControlBlockedM18";
    out["control_enabled"] = false;
    out["safety_lock"] = "CONTROL_DISABLED_M18";
    out["mode"] = "preview_only";
    out["message"] = "CONTROL_DISABLED_M18 — control endpoints disabled";
    sendJson(403, out);
  };

  server_.on("/api/control", HTTP_POST, rejectControl);
  server_.on("/api/manual-control", HTTP_POST, rejectControl);
  server_.on("/api/throttle", HTTP_POST, rejectControl);
  server_.on("/api/steering", HTTP_POST, rejectControl);
  server_.on("/api/arm", HTTP_POST, rejectControl);
  server_.on("/api/disarm", HTTP_POST, rejectControl);
  server_.on("/api/servo", HTTP_POST, rejectControl);
  server_.on("/api/motor", HTTP_POST, rejectControl);
  server_.on("/api/raw-send", HTTP_POST, rejectControl);
}

void WebServerManager::registerRoutes() {

  registerCommonRoutes();

  server_.onNotFound([this]() { sendError(404, "not found"); });

}

