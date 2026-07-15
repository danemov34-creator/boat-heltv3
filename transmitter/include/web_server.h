#pragma once

#include <WebServer.h>

#include <ArduinoJson.h>

#include "argo_joystick_store.h"

class App;

class WebServerManager {
 public:
  WebServerManager();

  bool begin(App* app);

  void stop();

  void loop();

 private:
  WebServer server_;
  App* app_ = nullptr;
  bool running_ = false;
  ArgoJoystickStore argo_joy_;

  void registerRoutes();
  void registerCommonRoutes();
  void registerArgoJoystickRoutes();
  void handleApOn();
  void handleApOff();
  void sendJson(int code, JsonDocument& doc);
  void sendOk(const char* message = "ok");
  void sendError(int code, const char* message);
  void sendPultFeatureFrozen();
  void sendControlDisabledM18(const char* detail);
  bool parseBody(JsonDocument& doc);
  bool serveStaticFile(const String& uri, bool noCache);
  String contentTypeFor(const String& path) const;
};

