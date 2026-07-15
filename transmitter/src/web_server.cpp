#include "web_server.h"



#include <Arduino.h>

#include <LittleFS.h>



#include "app.h"

#include "pult_feature.h"
#include "protocol_constants.h"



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

void WebServerManager::sendPultFeatureFrozen() {
  JsonDocument doc;
  doc["ok"] = false;
  doc["error"] = "pult_feature_frozen";
  doc["control_allowed"] = false;
  sendJson(403, doc);
}

void WebServerManager::sendControlDisabledM18(const char* detail) {
  argo_joy_.logBlocked(detail ? detail : "control_endpoint");
  JsonDocument doc;
  doc["ok"] = false;
  doc["event"] = "JoystickControlBlockedM18";
  doc["error"] = "CONTROL_DISABLED_M18";
  doc["control_enabled"] = false;
  doc["safety_lock"] = "CONTROL_DISABLED_M18";
  doc["mode"] = "preview_only";
  doc["message"] = detail ? detail : "CONTROL_DISABLED_M18";
  sendJson(403, doc);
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



void WebServerManager::registerCommonRoutes() {

  server_.on("/", HTTP_GET, [this]() {

    if (!serveStaticFile("/", true)) sendError(404, "index.html not found");

  });

  server_.on("/index.html", HTTP_GET, [this]() {

    if (!serveStaticFile("/index.html", true)) sendError(404, "index.html not found");

  });

  server_.on("/style.css", HTTP_GET, [this]() { serveStaticFile("/style.css", true); });

  server_.on("/app.js", HTTP_GET, [this]() { serveStaticFile("/app.js", true); });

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

    out["timeout_ms"] = app_->getAccessPointAutoStopTimeoutMs();

    out["remaining_ms"] = app_->getAccessPointAutoStopRemainingMs();

    sendJson(200, out);

  });



  server_.on("/api/protocol/ping", HTTP_POST, [this]() {

    String err;

    if (!app_->sendProtocolPing(err)) {

      sendError(400, err.c_str());

      return;

    }

    JsonDocument out;

    out["ok"] = true;

    out["status"] = "ping sent";

    sendJson(200, out);

  });



  server_.on("/api/test/send-ping", HTTP_POST, [this]() {

    String err;

    if (!app_->sendProtocolPing(err)) sendError(400, err.c_str());

    else sendOk("ping sent");

  });



  server_.on("/api/protocol/raw-test", HTTP_POST, [this]() {

    String err;

    if (!app_->sendRawTest(err)) sendError(500, err.c_str());

    else sendOk("raw test sent");

  });



  server_.on("/api/test/send-raw", HTTP_POST, [this]() {

    JsonDocument body;

    if (!parseBody(body)) {

      sendError(400, "invalid json");

      return;

    }

    const String line = body["line"] | "";

    if (line.length() == 0) {

      sendError(400, "line required");

      return;

    }

    if (!app_->lora().sendLine(line, "raw")) {

      sendError(500, "send failed");

      return;

    }

    sendOk("raw sent");

  });



  server_.on("/api/protocol/reset-stats", HTTP_POST, [this]() {

    app_->resetProtocolStats();

    sendOk("stats reset");

  });



  server_.on("/api/fleet", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getFleetJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/bind", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getBindJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/bind", HTTP_POST, [this]() {

    JsonDocument body;

    if (!parseBody(body)) {

      sendError(400, "invalid json");

      return;

    }

    const String vehicle_id = body["vehicle_id"] | "";

    if (vehicle_id.length() == 0) {

      sendError(400, "vehicle_id required");

      return;

    }

    String err;

    if (!app_->bindVehicle(vehicle_id, err)) {

      sendError(400, err.c_str());

      return;

    }

    JsonDocument out;

    app_->getBindJson(out);

    sendJson(200, out);

  });



  server_.on("/api/unbind", HTTP_POST, [this]() {

    app_->unbind();

    JsonDocument out;

    app_->getBindJson(out);

    sendJson(200, out);

  });



  server_.on("/api/bind/clear-local", HTTP_POST, [this]() {

    String err;

    if (!app_->clearLocalBind(err)) {

      sendError(400, err.c_str());

      return;

    }

    JsonDocument out;

    out["ok"] = true;

    out["local_only"] = true;

    out["warning"] =

        "TX local bind cleared. CMD may remain bound until local unbind on boat.";

    app_->getBindJson(out);

    sendJson(200, out);

  });



  server_.on("/api/manual-control", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->getManualControlJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/manual-control/enable", HTTP_POST, [this]() {
    sendControlDisabledM18("use /api/argo/local-control when NSU offline");
  });

  server_.on("/api/manual-control/disable", HTTP_POST, [this]() {
    app_->disableManualControl();
    String err;
    app_->stopLocalJoystickControl("manual_disable", err);
    sendOk("manual control disabled");
  });

  server_.on("/api/manual-control/send", HTTP_POST, [this]() {
    sendControlDisabledM18("use /api/argo/local-control/send when NSU offline");
  });

  server_.on("/api/manual-control/stop", HTTP_POST, [this]() {
    sendControlDisabledM18("use /api/argo/local-control/stop");
  });

  server_.on("/api/mode", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getModeJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/operation-mode", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getModeJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/mode", HTTP_POST, [this]() {
    JsonDocument out;
    out["ok"] = false;
    out["error"] = "operation_mode_read_only";
    out["operation_mode"] = "GATEWAY_NSU";
    sendJson(403, out);
  });

  server_.on("/api/operation-mode", HTTP_POST, [this]() {
    JsonDocument out;
    out["ok"] = false;
    out["error"] = "operation_mode_read_only";
    out["operation_mode"] = "GATEWAY_NSU";
    sendJson(403, out);
  });

  server_.on("/api/nsu-uplink/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getNsuUplinkStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/nsu-uplink/reset-stats", HTTP_POST, [this]() {
    app_->resetNsuUplinkStats();
    JsonDocument out;
    app_->getNsuUplinkStatusJson(out);
    sendJson(200, out);
  });

  server_.on("/api/nsu-uplink/send-test-to-nsu", HTTP_POST, [this]() {
    JsonDocument out;
    out["ok"] = app_->sendNsuTestLine();
    app_->getNsuUplinkStatusJson(out);
    sendJson(out["ok"] ? 200 : 500, out);
  });

  server_.on("/api/links", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getLinksJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/links/policy", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    JsonDocument out;
    String err;
    if (!app_->setLinkPolicy(body.as<JsonObjectConst>(), out, err)) {
      JsonDocument errDoc;
      errDoc["ok"] = false;
      errDoc["error"] = err;
      sendJson(400, errDoc);
      return;
    }
    sendJson(200, out);
  });

  server_.on("/api/links/config", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    JsonDocument out;
    String err;
    if (!app_->setLinkConfig(body.as<JsonObjectConst>(), out, err)) {
      JsonDocument errDoc;
      errDoc["ok"] = false;
      errDoc["error"] = err;
      sendJson(400, errDoc);
      return;
    }
    sendJson(200, out);
  });

  server_.on("/api/links/history", HTTP_GET, [this]() {
    String link = server_.hasArg("link") ? server_.arg("link") : app_->linkManager().activeLinkName();
    JsonDocument doc;
    app_->getLinkManagerHistoryJson(link, doc);
    sendJson(200, doc);
  });

  server_.on("/api/links/reset-stats", HTTP_POST, [this]() {
    JsonDocument body;
    String link;
    if (parseBody(body)) link = body["link"] | "";
    app_->resetLinkStats(link);
    JsonDocument out;
    app_->getLinksJson(out);
    sendJson(200, out);
  });

  server_.on("/api/link-history", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getLinkHistoryJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/range-test", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getRangeTestJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/range-test/start", HTTP_POST, [this]() {
    String err;
    if (!app_->startRangeTest(err)) sendError(400, err.c_str());
    else sendOk("range test started");
  });

  server_.on("/api/range-test/stop", HTTP_POST, [this]() {
    app_->stopRangeTest();
    sendOk("range test stopped");
  });

  server_.on("/api/range-test/reset", HTTP_POST, [this]() {
    app_->resetRangeTest();
    sendOk("range test reset");
  });

  server_.on("/api/control-routing", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getControlRoutingJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/vehicle/select", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    const String vehicle_id = body["vehicle_id"] | "";
    if (vehicle_id.length() == 0) {
      sendError(400, "vehicle_id required");
      return;
    }
    String err;
    if (!app_->selectVehicle(vehicle_id, err)) {
      sendError(400, err.c_str());
      return;
    }
    JsonDocument out;
    app_->getModeJson(out);
    sendJson(200, out);
  });

  server_.on("/api/pult/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getPultStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/pult", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getPultInputStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/pult/select-driver", HTTP_POST, [this]() {
    if (pultFeatureFrozen()) {
      sendPultFeatureFrozen();
      return;
    }
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    const String driver = body["driver"] | "";
    String err;
    if (!app_->selectPultDriver(driver.c_str(), err)) {
      JsonDocument out;
      out["ok"] = false;
      out["error"] = err;
      out["reason"] = app_->pultDriverLastError(driver.c_str());
      sendJson(400, out);
      return;
    }
    JsonDocument out;
    out["ok"] = true;
    app_->getPultStatusJson(out);
    sendJson(200, out);
  });

  server_.on("/api/pult/virtual-input", HTTP_POST, [this]() {
    if (pultFeatureFrozen()) {
      sendPultFeatureFrozen();
      return;
    }
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    if (!app_->setPultVirtualInput(body["throttle"] | 0, body["steering"] | 0, body["aux1"] | 0,
                                   body["aux2"] | 0)) {
      sendPultFeatureFrozen();
      return;
    }
    JsonDocument out;
    out["ok"] = true;
    app_->getPultStatusJson(out);
    sendJson(200, out);
  });

  server_.on("/api/pult/hid-mapping", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getPultHidMappingJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/pult/hid-mapping", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    String err;
    if (!app_->setPultHidMapping(body.as<JsonObject>(), err)) {
      JsonDocument out;
      out["ok"] = false;
      out["error"] = err;
      sendJson(400, out);
      return;
    }
    JsonDocument out;
    out["ok"] = true;
    app_->getPultHidMappingJson(out);
    app_->getPultStatusJson(out);
    sendJson(200, out);
  });

  server_.on("/api/pult/hid-calibrate-neutral", HTTP_POST, [this]() {
    app_->calibratePultHidNeutral();
    JsonDocument out;
    out["ok"] = true;
    app_->getPultHidMappingJson(out);
    sendJson(200, out);
  });

  server_.on("/api/pult/hid-mapping-reset", HTTP_POST, [this]() {
    app_->resetPultHidMapping();
    JsonDocument out;
    out["ok"] = true;
    app_->getPultHidMappingJson(out);
    sendJson(200, out);
  });

  server_.on("/api/pult/reset-reports", HTTP_POST, [this]() {
    app_->resetPultReportCount();
    JsonDocument out;
    out["ok"] = true;
    app_->getPultInputStatusJson(out);
    sendJson(200, out);
  });

  server_.on("/api/usb-host/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getUsbHostStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/usb-host/reset-stats", HTTP_POST, [this]() {
    app_->resetUsbHostStats();
    JsonDocument out;
    out["ok"] = true;
    app_->getUsbHostStatusJson(out);
    sendJson(200, out);
  });

  server_.on("/api/direct-single", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getDirectSingleJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/direct-single/select-vehicle", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    const String vehicle_id = body["vehicle_id"] | "";
    String err;
    if (!app_->selectVehicle(vehicle_id, err)) {
      sendError(400, err.c_str());
      return;
    }
    JsonDocument out;
    app_->getDirectSingleJson(out);
    sendJson(200, out);
  });

  server_.on("/api/direct-single/enable-control", HTTP_POST, [this]() {
    if (pultFeatureFrozen()) {
      sendPultFeatureFrozen();
      return;
    }
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    const bool confirmed = body["confirmed"] | false;
    String err;
    if (!app_->enableDirectSingleControl(confirmed, err)) {
      sendError(400, err.c_str());
      return;
    }
    JsonDocument out;
    out["ok"] = true;
    app_->getDirectSingleJson(out);
    sendJson(200, out);
  });

  server_.on("/api/direct-single/disable-control", HTTP_POST, [this]() {
    app_->disableDirectSingleControl();
    JsonDocument out;
    out["ok"] = true;
    app_->getDirectSingleJson(out);
    sendJson(200, out);
  });

  server_.on("/api/direct-single/stop", HTTP_POST, [this]() {
    if (pultFeatureFrozen()) {
      sendPultFeatureFrozen();
      return;
    }
    String err;
    if (!app_->directSingleStop(err)) {
      sendError(400, err.c_str());
      return;
    }
    JsonDocument out;
    out["ok"] = true;
    app_->getDirectSingleJson(out);
    sendJson(200, out);
  });

  server_.on("/api/safe-mode/clear", HTTP_POST, [this]() {
    if (!app_->clearSafeMode()) {
      sendError(500, "clear failed");
      return;
    }
    JsonDocument out;
    app_->getModeJson(out);
    sendJson(200, out);
  });

  server_.on("/api/safe-mode", HTTP_POST, [this]() {
    app_->activateSafeMode();
    if (!app_->isAccessPointActive()) app_->startAccessPoint();
    JsonDocument out;
    app_->getModeJson(out);
    sendJson(200, out);
  });

  server_.on("/api/lora", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->lora().getStatusJson(doc);

    sendJson(200, doc);

  });



  server_.on("/api/leds", HTTP_GET, [this]() {

    JsonDocument doc;

    app_->indicators().getStatusJson(doc);

    sendJson(200, doc);

  });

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
    JsonDocument local;
    app_->getLocalJoystickStatusJson(local);
    doc["local_joystick"] = local.as<JsonObject>();
    sendJson(200, doc);
  });

  server_.on("/api/argo/local-control/status", HTTP_GET, [this]() {
    JsonDocument doc;
    app_->getLocalJoystickStatusJson(doc);
    sendJson(200, doc);
  });

  server_.on("/api/argo/local-control/send", HTTP_POST, [this]() {
    JsonDocument body;
    if (!parseBody(body)) {
      sendError(400, "invalid json");
      return;
    }
    if (!app_->localJoystickFailoverAllowed()) {
      sendControlDisabledM18("local_control_not_allowed");
      return;
    }
    if (body["control_enabled"].is<bool>() && !(body["control_enabled"] | false)) {
      // ignore
    }
    const int thr = body["throttle"] | body["thr"] | 0;
    const int str = body["steering"] | body["str"] | 0;
    const bool deadman = body["deadman"] | body["deadman_active"] | false;
    String err;
    if (!app_->sendLocalJoystickControl(thr, str, deadman, err)) {
      JsonDocument out;
      out["ok"] = false;
      out["event"] = "LocalJoystickBlocked";
      out["reason"] = err;
      app_->getLocalJoystickStatusJson(out);
      sendJson(403, out);
      return;
    }
    JsonDocument out;
    out["ok"] = true;
    out["sent"] = true;
    out["throttle"] = thr;
    out["steering"] = str;
    out["src"] = "local_joystick_failover";
    sendJson(200, out);
  });

  server_.on("/api/argo/local-control/stop", HTTP_POST, [this]() {
    String err;
    if (!app_->stopLocalJoystickControl("operator", err)) {
      sendError(400, err.c_str());
      return;
    }
    JsonDocument out;
    out["ok"] = true;
    out["stopped"] = true;
    app_->getLocalJoystickStatusJson(out);
    sendJson(200, out);
  });

  auto rejectControl = [this]() {
    sendControlDisabledM18("forbidden_endpoint");
  };

  server_.on("/api/control", HTTP_POST, rejectControl);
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

