// routes_system.cpp
#include "routes_system.h"
#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "http_json.hpp"
#include "app.h"          // CFG, saveConfig/loadConfig
#include "app_display.h"  // ensureOledReady()
#include "app_lora.h"     // loraSafeTransmit()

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

// sehr kurzer OLED-Test (ohne direkte display-Nutzung)
static bool test_oled() {
  // Versuche nur, das OLED „bereit“ zu bekommen.
  // Wenn das klappt, werten wir es als OK.
  return ensureOledReady();
}

// minimaler LoRa-TX-Test (ohne Gegenstelle ok)
static bool test_lora_tx() {
  String f = "{\"t\":\"evt\",\"topic\":\"hello\",\"pl\":{\"from\":\"gw\"},\"v\":1}";
  int st = loraSafeTransmit(f);
  // RadioLib: Erfolg == 0 (RADIOLIB_ERR_NONE), vermeiden hartes Include
  return st == 0;
}

void register_system_routes(AsyncWebServer& server) {
  // GET /health
  server.on("/health", HTTP_GET, [](AsyncWebServerRequest* req){
    JsonDocument doc;
    doc["ok"] = true;

    IPAddress ip = (WiFi.getMode()==WIFI_AP) ? WiFi.softAPIP() : WiFi.localIP();
    doc["ip"] = ip.toString();
    doc["wifi_ap"] = (WiFi.getMode()==WIFI_AP);

    JsonObject l = doc["lora"].to<JsonObject>();
    l["freq"] = CFG.LORA_FREQ_MHZ;
    l["bw"]   = CFG.LORA_BW_KHZ;
    l["sf"]   = CFG.LORA_SF;
    l["cr"]   = CFG.LORA_CR;
    l["preamble"] = CFG.LORA_PREAMBLE;
    l["pwr"]  = CFG.LORA_PWR_DBM;

    if (lastRx.length()) doc["last_rx"] = lastRx;

    send_ok(req, doc);
  });

  // GET /selftest — kurze Checks & Zeiten
  server.on("/selftest", HTTP_GET, [](AsyncWebServerRequest* req){
    JsonDocument out;

    // OLED
    uint32_t t0 = millis();
    bool oled_ok = test_oled();
    out["oled"]["ok"] = oled_ok;
    out["oled"]["ms"] = (int)(millis() - t0);

    // LoRa (Sendeversuch)
    t0 = millis();
    bool lora_ok = test_lora_tx();
    out["lora"]["ok"] = lora_ok;
    out["lora"]["ms"] = (int)(millis() - t0);

    // WiFi
    t0 = millis();
    bool wifi_ok = (WiFi.getMode() == WIFI_AP) || (WiFi.status() == WL_CONNECTED);
    out["wifi"]["ok"] = wifi_ok;
    out["wifi"]["ms"] = (int)(millis() - t0);

    // FS
    t0 = millis();
    bool fs_ok = LittleFS.totalBytes() > 0;
    out["fs"]["ok"] = fs_ok;
    out["fs"]["ms"] = (int)(millis() - t0);

    out["ok"] = (oled_ok && lora_ok && wifi_ok && fs_ok);
    send_ok(req, out);
  });

  // POST /config/reset — Defaults setzen, optional reboot
  server.on("/config/reset", HTTP_POST,
    [](AsyncWebServerRequest* req){
      JsonDocument h; h["ok"] = true; h["hint"] = "Konfiguration auf Werkseinstellungen gesetzt";
      send_ok(req, h);
    },
    nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      bool want_reboot = false;
      if (data && len) {
        JsonDocument in;
        if (!deserializeJson(in, data, len)) {
          if (in["reboot"].is<bool>() && in["reboot"].as<bool>()) want_reboot = true;
        }
      }
      // Defaults laden/speichern
      AppConfig def;
      CFG = def;
      saveConfig();

      if (want_reboot) schedule_restart(300);
    }
  );
}
