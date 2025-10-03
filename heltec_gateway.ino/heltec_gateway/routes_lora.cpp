// routes_lora.cpp — LoRa HTTP Endpoints (params, stats, status, apply, flush, reset)
// Kompatibel zu ArduinoJson v7+, ESPAsyncWebServer

#include "routes_lora.h"
#include <Arduino.h>
#include <ArduinoJson.h>

#include "app.h"          // CFG, saveConfig()
#include "app_lora.h"     // loraApplyParams(), loraFlush(), loraGetStats(...), loraReset()
#include "http_json.hpp"  // send_ok(), send_err()

// params als Objekt befüllen
static void json_lora_params(JsonObject obj) {
  obj["freq"]     = CFG.LORA_FREQ_MHZ;
  obj["bw"]       = CFG.LORA_BW_KHZ;
  obj["sf"]       = CFG.LORA_SF;
  obj["cr"]       = CFG.LORA_CR;
  obj["preamble"] = CFG.LORA_PREAMBLE;
  obj["pwr"]      = CFG.LORA_PWR_DBM;
}

void register_lora_routes(AsyncWebServer& server) {
  // --------- CORS/Preflight (optional; harmlos wenn nicht gebraucht) ----------
  server.on("/lora/params", HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });
  server.on("/lora/stats",  HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });
  server.on("/lora/status", HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });
  server.on("/lora/apply",  HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });
  server.on("/lora/flush",  HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });
  server.on("/lora/reset",  HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });

  // ---------------------------- GET /lora/params ------------------------------
  server.on("/lora/params", HTTP_GET, [](AsyncWebServerRequest* req){
    JsonDocument out;
    json_lora_params(out["params"].to<JsonObject>());
    out["ok"] = true;
    send_ok(req, out);
  });

  // ---------------------------- POST /lora/params -----------------------------
  // Partial-Update; Body-Beispiel: {"freq":869.525,"sf":7,"save":true}
  server.on("/lora/params", HTTP_POST,
    [](AsyncWebServerRequest* req){
      // Hinweis für Browser-POST ohne Body
      req->send(200, "application/json",
        "{\"ok\":true,\"hint\":\"POST JSON {freq,bw,sf,cr,preamble,pwr,save?}\"}");
    },
    nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      JsonDocument in;
      if (deserializeJson(in, data, len)) {
        send_err(req, 400, "bad_json");
        return;
      }
      const bool wantSave = in["save"].is<bool>() ? in["save"].as<bool>() : false;

      // Feldweise übernehmen, falls vorhanden
      if (in["freq"].is<float>())    CFG.LORA_FREQ_MHZ = in["freq"].as<float>();
      if (in["bw"].is<float>())      CFG.LORA_BW_KHZ   = in["bw"].as<float>();
      if (in["sf"].is<int>())        CFG.LORA_SF       = in["sf"].as<int>();
      if (in["cr"].is<int>())        CFG.LORA_CR       = in["cr"].as<int>();
      if (in["preamble"].is<int>())  CFG.LORA_PREAMBLE = in["preamble"].as<int>();
      if (in["pwr"].is<int>())       CFG.LORA_PWR_DBM  = in["pwr"].as<int>();

      // Auf Modem anwenden
      if (!loraApplyParams()) {
        send_err(req, 500, "apply_failed");
        return;
      }

      bool saved = false;
      if (wantSave) saved = saveConfig();

      JsonDocument out;
      json_lora_params(out["params"].to<JsonObject>());
      out["applied"] = true;
      out["saved"]   = saved;
      out["ok"]      = true;
      send_ok(req, out);
    }
  );

  // ----------------------------- GET /lora/stats ------------------------------
  // Reiner, schneller Poll-Endpunkt für UI (ohne Watch-Funk)
  server.on("/lora/stats", HTTP_GET, [](AsyncWebServerRequest* req){
    JsonDocument out;
    JsonDocument statsDoc;
    loraGetStats(statsDoc);                 // füllt stats{tx,rx,last_tx,rssi,snr} (falls vorhanden)
    out["stats"] = statsDoc.as<JsonVariant>();
    out["ok"] = true;
    send_ok(req, out);
  });

  // ----------------------------- GET /lora/status -----------------------------
  // Kombiniert aktuelle Modem-Parameter + leichte Statistik (UI-friendly)
  server.on("/lora/status", HTTP_GET, [](AsyncWebServerRequest* req){
    JsonDocument out;
    json_lora_params(out["params"].to<JsonObject>());
    JsonDocument statsDoc;
    loraGetStats(statsDoc);
    out["stats"] = statsDoc.as<JsonVariant>();
    out["ok"] = true;
    send_ok(req, out);
  });

  // ----------------------------- POST /lora/apply -----------------------------
  // Falls du Params via separatem Endpoint anwenden willst (alias zu POST /lora/params ohne Änderung)
  server.on("/lora/apply", HTTP_POST, [](AsyncWebServerRequest* req){
    if (!loraApplyParams()) { send_err(req, 500, "apply_failed"); return; }
    JsonDocument out;
    json_lora_params(out["params"].to<JsonObject>());
    out["ok"] = true;
    send_ok(req, out);
  });

  // ----------------------------- POST /lora/flush -----------------------------
  server.on("/lora/flush", HTTP_POST, [](AsyncWebServerRequest* req){
    const bool ok = loraFlush();
    if (!ok) { send_err(req, 500, "flush_failed"); return; }
    JsonDocument out; out["ok"] = true;
    send_ok(req, out);
  });

  // ----------------------------- POST /lora/reset -----------------------------
  server.on("/lora/reset", HTTP_POST, [](AsyncWebServerRequest* req){
    loraReset();
    JsonDocument out; out["ok"] = true;
    send_ok(req, out);
  });
}
