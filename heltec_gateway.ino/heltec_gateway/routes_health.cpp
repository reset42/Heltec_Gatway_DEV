// routes_health.cpp (ArduinoJson v7+ kompatibel, ohne Deprecation-Warnings)
#include "build_info.h"
#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <AsyncJson.h>
#include <ArduinoJson.h>

static uint64_t uptime_ms() { return (uint64_t)millis(); }
static String ip_to_str(IPAddress ip) { return ip.toString(); }

void setupRoutesHealth(AsyncWebServer& server)
{
  server.on("/health", HTTP_GET, [](AsyncWebServerRequest* req){
    auto* resp = new AsyncJsonResponse(/*maxSize*/2048);
    JsonObject root = resp->getRoot();

    // Basis
    root["ok"]      = true;
    root["name"]    = APP_NAME;
    root["version"] = APP_VERSION;

    // build{}
    {
      JsonObject build = root["build"].to<JsonObject>();
      build["date"] = BUILD_DATE;
      build["time"] = BUILD_TIME;
      build["git"]  = GIT_HASH;
      build["iso"]  = build_iso8601();
    }

    // system{}
    {
      JsonObject sys = root["system"].to<JsonObject>();
      sys["chip"]         = ESP.getChipModel();
      sys["sdk"]          = ESP.getSdkVersion();
      sys["cpu_mhz"]      = (int)getCpuFrequencyMhz();
      sys["reset_reason"] = (int)esp_reset_reason();
    }

    // uptime
    root["uptime_ms"] = (uint64_t)uptime_ms();

    // heap{}
    {
      JsonObject heap = root["heap"].to<JsonObject>();
      heap["free"]      = (uint32_t)ESP.getFreeHeap();
      heap["min"]       = (uint32_t)ESP.getMinFreeHeap();
      heap["max_alloc"] = (uint32_t)ESP.getMaxAllocHeap();
    }

    // psram{}
    {
      JsonObject psram = root["psram"].to<JsonObject>();
    #if defined(BOARD_HAS_PSRAM) || (CONFIG_SPIRAM_SUPPORT)
      psram["size"] = (uint32_t)ESP.getPsramSize();
      psram["free"] = (uint32_t)ESP.getFreePsram();
      psram["ok"]   = ESP.getPsramSize() > 0;
    #else
      psram["ok"]   = false;
    #endif
    }

    // sketch{}
    {
      JsonObject sketch = root["sketch"].to<JsonObject>();
      sketch["size"] = (uint32_t)ESP.getSketchSize();
      sketch["free"] = (uint32_t)ESP.getFreeSketchSpace();
    }

    // wifi{}
    {
      JsonObject wifi = root["wifi"].to<JsonObject>();
      wl_status_t st  = WiFi.status();
      wifi["status"]    = (int)st;
      wifi["connected"] = (st == WL_CONNECTED);
      if (st == WL_CONNECTED) {
        wifi["ssid"]    = WiFi.SSID();
        wifi["ip"]      = ip_to_str(WiFi.localIP());
        wifi["rssi"]    = (int)WiFi.RSSI();
        wifi["bssid"]   = WiFi.BSSIDstr();
        wifi["channel"] = (int)WiFi.channel();
      }
    }

    resp->setLength();           // korrektes Content-Length setzen
    req->send(resp);
  });
}
