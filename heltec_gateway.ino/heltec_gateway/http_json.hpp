// http_json.hpp
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

inline void send_ok(AsyncWebServerRequest* req, JsonDocument& doc) {
  doc["ok"] = true;
  String out; serializeJson(doc, out);
  req->send(200, "application/json", out);
}
inline void send_ok_str(AsyncWebServerRequest* req, const String& bodyJson) {
  req->send(200, "application/json", bodyJson);
}
inline void send_err(AsyncWebServerRequest* req, int code, const char* err, const char* info=nullptr) {
  JsonDocument d;
  d["ok"] = false;
  d["err"] = err;
  if (info) d["info"] = info;
  String out; serializeJson(d, out);
  req->send(code, "application/json", out);
}
