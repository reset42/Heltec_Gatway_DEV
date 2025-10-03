// routes_config.cpp
#include "routes_config.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "http_json.hpp"
#include "app.h"

extern const char* CONFIG_PATH;

void register_config_routes(AsyncWebServer& server) {
  // GET /config
  server.on("/config", HTTP_GET, [](AsyncWebServerRequest* req){
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (!f) { send_err(req, 500, "config_open_failed"); return; }
    String s = f.readString(); f.close();
    req->send(200, "application/json", s);
  });

  // POST /config  (raw-JSON body)
  server.on("/config", HTTP_POST, [](AsyncWebServerRequest* req){
    req->send(200, "application/json", "{\"ok\":true,\"hint\":\"POST raw JSON to /config body\"}");
  }, nullptr, [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) { send_err(req, 400, "bad_json"); return; }

    if (doc["WIFI_AP_ENABLE"].is<bool>())        CFG.WIFI_AP_ENABLE = doc["WIFI_AP_ENABLE"].as<bool>();
    if (doc["WIFI_AP_SSID"].is<const char*>())   CFG.WIFI_AP_SSID   = doc["WIFI_AP_SSID"].as<const char*>();
    if (doc["WIFI_AP_PSK"].is<const char*>())    CFG.WIFI_AP_PSK    = doc["WIFI_AP_PSK"].as<const char*>();
    if (doc["WIFI_HOSTNAME"].is<const char*>())  CFG.WIFI_HOSTNAME  = doc["WIFI_HOSTNAME"].as<const char*>();
    if (doc["STA_SSID"].is<const char*>())       CFG.STA_SSID       = doc["STA_SSID"].as<const char*>();
    if (doc["STA_PSK"].is<const char*>())        CFG.STA_PSK        = doc["STA_PSK"].as<const char*>();

    if (doc["LORA_FREQ"].is<float>())            CFG.LORA_FREQ_MHZ  = doc["LORA_FREQ"].as<float>();
    if (doc["LORA_BW"].is<float>())              CFG.LORA_BW_KHZ    = doc["LORA_BW"].as<float>();
    if (doc["LORA_SF"].is<int>())                CFG.LORA_SF        = doc["LORA_SF"].as<int>();
    if (doc["LORA_CR"].is<int>())                CFG.LORA_CR        = doc["LORA_CR"].as<int>();
    if (doc["LORA_PREAMBLE"].is<int>())          CFG.LORA_PREAMBLE  = doc["LORA_PREAMBLE"].as<int>();
    if (doc["LORA_PWR"].is<int>())               CFG.LORA_PWR_DBM   = doc["LORA_PWR"].as<int>();
    if (doc["EVENTBUS_PSK"].is<const char*>())   CFG.EVENTBUS_PSK   = doc["EVENTBUS_PSK"].as<const char*>();

    bool ok = saveConfig();
    req->send(ok ? 200 : 500, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
  });
}
