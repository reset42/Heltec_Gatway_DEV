// routes_wifi.cpp
#include "routes_wifi.h"
#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include "http_json.hpp"

// -----------------------------------------------------------------------------
// Kompatibles WiFi-Event-Tracking (ESP32 Arduino Core 2.x+)
// -----------------------------------------------------------------------------
static volatile bool     s_staConnected        = false;
static volatile uint32_t s_staConnectedSinceMs = 0;
static volatile uint32_t s_staLastChangeMs     = 0;
static bool              s_wifiEventsInit      = false;

// Handler-Signatur für neue Cores (arduino_event_id_t/arduino_event_info_t)
static void onWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  (void)info;
  s_staLastChangeMs = millis();
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      s_staConnected = true;
      s_staConnectedSinceMs = millis();
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      s_staConnected = false;
      break;
    default:
      break;
  }
}

static void ensureWifiEventsInit() {
  if (s_wifiEventsInit) return;
  WiFi.onEvent(onWifiEvent);
  // Falls schon verbunden beim Start
  if (WiFi.status() == WL_CONNECTED) {
    s_staConnected = true;
    s_staConnectedSinceMs = millis();
  }
  s_wifiEventsInit = true;
}

// -----------------------------------------------------------------------------
// Helfer
// -----------------------------------------------------------------------------
static const char* wifiModeStr() {
  wifi_mode_t m = WiFi.getMode();
  switch (m) {
    case WIFI_MODE_NULL:   return "OFF";
    case WIFI_MODE_STA:    return "STA";
    case WIFI_MODE_AP:     return "AP";
    case WIFI_MODE_APSTA:  return "AP+STA";
    default:               return "UNKNOWN";
  }
}

static void putIp(JsonObject obj, const char* k, IPAddress ip) {
  if ((uint32_t)ip != 0) obj[k] = ip.toString();
}

// kleine Hilfsfunktion: bisherigen /wifi/state-Body befüllen (abwärtskompatibel)
static void json_wifi_state_legacy(JsonVariant v) {
  JsonObject obj = v.to<JsonObject>();
  if (WiFi.getMode() == WIFI_AP) {
    obj["mode"] = "AP";
    obj["ssid"] = WiFi.softAPSSID();
    obj["ip"]   = WiFi.softAPIP().toString();
  } else {
    obj["mode"]  = "STA";
    obj["ssid"]  = WiFi.SSID();
    obj["ip"]    = WiFi.localIP().toString();
    obj["rssi"]  = WiFi.RSSI();
    obj["state"] = (WiFi.status() == WL_CONNECTED);
  }
}

static void fillSta(JsonObject sta) {
  sta["connected"] = (WiFi.status() == WL_CONNECTED);

  String ssid = WiFi.SSID();
  if (ssid.length()) sta["ssid"] = ssid;

  if (WiFi.BSSID())  sta["bssid"] = WiFi.BSSIDstr();

  int32_t rssi = WiFi.RSSI();
  if (rssi != 0) sta["rssi"] = rssi;

  int ch = WiFi.channel();
  if (ch > 0) sta["channel"] = ch;

  putIp(sta, "ip",       WiFi.localIP());
  putIp(sta, "gateway",  WiFi.gatewayIP());
  putIp(sta, "subnet",   WiFi.subnetMask());
  putIp(sta, "dns1",     WiFi.dnsIP(0));
  putIp(sta, "dns2",     WiFi.dnsIP(1));

  String mac = WiFi.macAddress();
  if (mac.length()) sta["mac"] = mac;

  const char* hn = WiFi.getHostname();
  if (hn && *hn) sta["hostname"] = hn;

  if (s_staConnected && s_staConnectedSinceMs > 0) {
    sta["connected_since_ms"] = (int)s_staConnectedSinceMs;
    sta["network_uptime_ms"]  = (int)(millis() - s_staConnectedSinceMs);
  } else {
    sta["connected_since_ms"] = 0;
    sta["network_uptime_ms"]  = 0;
  }
}

static void fillAp(JsonObject ap) {
  String ssid = WiFi.softAPSSID();
  if (ssid.length()) ap["ssid"] = ssid;

  putIp(ap, "ip", WiFi.softAPIP());

  String mac = WiFi.softAPmacAddress();
  if (mac.length()) ap["mac"] = mac;

  int ch = WiFi.channel();
  if (ch > 0) ap["channel"] = ch;

  int n = WiFi.softAPgetStationNum();
  if (n >= 0) ap["stations"] = n;
}

// Reboot zeitversetzt (damit HTTP-Antwort rausgeht)
static void schedule_restart(uint32_t delay_ms = 300) {
  xTaskCreatePinnedToCore(
    [](void* arg){
      uint32_t ms = (uint32_t)arg;
      vTaskDelay(pdMS_TO_TICKS(ms));
      ESP.restart();
      vTaskDelete(nullptr);
    },
    "rebootTask", 2048, (void*)delay_ms, 1, nullptr, 1
  );
}

// -----------------------------------------------------------------------------
// Routes
// -----------------------------------------------------------------------------
void register_wifi_routes(AsyncWebServer& server) {
  // GET /wifi/scan (unverändert)
  server.on("/wifi/scan", HTTP_GET, [](AsyncWebServerRequest* req){
    int n = WiFi.scanNetworks();
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (int i = 0; i < n; ++i) {
      JsonObject o = arr.add<JsonObject>();
      o["ssid"]  = WiFi.SSID(i);
      o["rssi"]  = WiFi.RSSI(i);
      o["enc"]   = WiFi.encryptionType(i);
      o["bssid"] = WiFi.BSSIDstr(i);
      o["ch"]    = WiFi.channel(i);
    }
    send_ok(req, doc);
  });

  // GET /wifi/state (legacy-kompatibel)
  server.on("/wifi/state", HTTP_GET, [](AsyncWebServerRequest* req){
    JsonDocument doc;
    json_wifi_state_legacy(doc["state"].to<JsonVariant>());
    send_ok(req, doc);
  });

  // GET /wifi/status (NEU – detailliert)
  server.on("/wifi/status", HTTP_GET, [](AsyncWebServerRequest* req){
    ensureWifiEventsInit();

    JsonDocument out;
    out["ok"]   = true;
    out["mode"] = wifiModeStr();

    JsonObject sta = out["sta"].to<JsonObject>();
    JsonObject ap  = out["ap"].to<JsonObject>();
    fillSta(sta);
    fillAp(ap);

    out["summary"] = (WiFi.getMode()==WIFI_MODE_AP) ? "AP"
                     : (WiFi.status()==WL_CONNECTED ? "STA:connected" : "STA:disconnected");

    // Letzter Statuswechsel (Debug/Diag)
    out["last_change_ms"] = (int)s_staLastChangeMs;

    send_ok(req, out);
  });

  // POST /wifi/connect  — Body: {"ssid":"...","pwd":"...","save":true} (unverändert)
  server.on("/wifi/connect", HTTP_POST,
    [](AsyncWebServerRequest* req){
      JsonDocument doc; doc["ok"] = true; doc["note"] = "connecting";
      send_ok(req, doc);
    },
    nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      JsonDocument in;
      if (deserializeJson(in, data, len)) return;

      String ssid = in["ssid"].is<const char*>() ? String(in["ssid"].as<const char*>()) : "";
      String pwd  = in["pwd"].is<const char*>()  ? String(in["pwd"].as<const char*>())  : "";
      bool save   = in["save"].is<bool>() ? in["save"].as<bool>() : false;
      (void)save; // hier nur „soft connect“, persistente CFG optional extern

      if (!ssid.length()) return;

      WiFi.disconnect(true, true);
      WiFi.mode(WIFI_STA);
      WiFi.begin(ssid.c_str(), pwd.c_str());

      unsigned long t0 = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);

      if (WiFi.status() == WL_CONNECTED) {
        // optional: CFG.* setzen + saveConfig() (außerhalb dieses Moduls)
      }
    }
  );

  // POST /wifi/reboot  — optional ?delay_ms=... (unverändert)
  server.on("/wifi/reboot", HTTP_POST, [](AsyncWebServerRequest* req){
    uint32_t delay_ms = 300;
    if (req->hasParam("delay_ms")) {
      delay_ms = req->getParam("delay_ms")->value().toInt();
      if (delay_ms < 50) delay_ms = 50;
      if (delay_ms > 10000) delay_ms = 10000;
    }
    JsonDocument out;
    out["ok"] = true;
    out["note"] = "restarting";
    out["delay_ms"] = (int)delay_ms;
    send_ok(req, out);

    schedule_restart(delay_ms);
  });
}
