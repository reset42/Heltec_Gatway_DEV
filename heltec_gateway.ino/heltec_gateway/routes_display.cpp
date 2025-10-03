// routes_display.cpp
#include "routes_display.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include "http_json.hpp"
#include "app.h"          // CFG
#include "app_display.h"  // ensureOledReady(), displayPower(), displayLines()

// weicher Status nur in der Route tracked:
static volatile bool     s_dsp_powered     = true;   // setup() schaltet ON
static volatile uint32_t s_dsp_last_api_ms = 0;

static inline void mark_display_api_touch() { s_dsp_last_api_ms = millis(); }

void register_display_routes(AsyncWebServer& server) {
  // ---------- /display/text ----------
  server.on("/display/text", HTTP_POST,
    [](AsyncWebServerRequest* req){},
    nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      JsonDocument doc;
      if (deserializeJson(doc, data, len)) {
        send_err(req, 400, "bad_json");
        return;
      }
      JsonArrayConst lines = doc["lines"].is<JsonArrayConst>() ? doc["lines"].as<JsonArrayConst>() : JsonArrayConst();
      String align = doc["align"].is<const char*>() ? String(doc["align"].as<const char*>()) : "left";
      if (lines.isNull()) { send_err(req, 400, "missing_lines"); return; }
      if (!ensureOledReady()) { send_err(req, 503, "oled_offline"); return; }

      displayLines(lines, align);
      mark_display_api_touch();

      JsonDocument out; out["ok"] = true;
      send_ok(req, out);
    }
  );

  // ---------- /display/power ----------
  server.on("/display/power", HTTP_POST,
    [](AsyncWebServerRequest* req){},
    nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      JsonDocument doc;
      if (deserializeJson(doc, data, len)) { send_err(req, 400, "bad_json"); return; }
      bool on = doc["on"].is<bool>() ? doc["on"].as<bool>() : true;

      displayPower(on);
      s_dsp_powered = on;
      mark_display_api_touch();

      JsonDocument resp; resp["ok"] = true; resp["powered"] = s_dsp_powered;
      send_ok(req, resp);
    }
  );

  // ---------- /display/pattern ----------
  // Kein direkter "display" Zugriff hier; wir rendern ein kleines Schachbrett als Text.
  server.on("/display/pattern", HTTP_POST, [](AsyncWebServerRequest* req){
    if (!ensureOledReady()) { send_err(req, 503, "oled_offline"); return; }
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    arr.add("██  ██  ██  ██");
    arr.add("  ██  ██  ██  ");
    arr.add("██  ██  ██  ██");
    arr.add("  ██  ██  ██  ");
    displayLines(arr, "center");
    mark_display_api_touch();

    JsonDocument out; out["ok"] = true;
    send_ok(req, out);
  });

  // ---------- /display/clear ----------
  // “Clear” über Text-API: eine leere Zeile zentriert; avoids direkter Display-Objekt-Zugriff.
  server.on("/display/clear", HTTP_POST, [](AsyncWebServerRequest* req){
    if (!ensureOledReady()) { send_err(req, 503, "oled_offline"); return; }
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    arr.add("");  // eine blanke Zeile; deine displayLines()-Impl löscht i.d.R. vorher
    displayLines(arr, "left");
    mark_display_api_touch();

    JsonDocument out; out["ok"] = true;
    send_ok(req, out);
  });

  // ---------- /display/bigtext ----------
  server.on("/display/bigtext", HTTP_POST,
    [](AsyncWebServerRequest* req){},
    nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      JsonDocument doc;
      if (deserializeJson(doc, data, len)) { send_err(req, 400, "bad_json"); return; }

      const char* s      = doc["text"].is<const char*>() ? doc["text"].as<const char*>() : "Hello";
      String align       = doc["align"].is<const char*>() ? String(doc["align"].as<const char*>()) : "center";
      uint8_t scale      = doc["scale"].is<int>() ? (uint8_t)doc["scale"].as<int>() : 2; // Default: doppelte Schrift
      int max_lines      = doc["max_lines"].is<int>() ? (int)doc["max_lines"] : 4;       // bei Wrap
      bool ellipsis_last = doc["ellipsis"].is<bool>() ? (bool)doc["ellipsis"] : true;

      if (!ensureOledReady()) { send_err(req, 503, "oled_offline"); return; }

      // bei kurzer Zeile: direkt groß & zentriert rendern
      String txt = String(s);
      txt.trim();

      // Spalten pro Line abhängig von scale:
      const int COLS = max(1, (int)(128 / (6 * max<int>(1, scale))));  // 6 px per char @ scale
      if ((int)txt.length() <= COLS) {
        displayBigText(txt, scale, align);
      } else {
        // Wortweiser Wrap anhand COLS
        DynamicJsonDocument d2(1024);
        JsonArray lines = d2.to<JsonArray>();

        int pos = 0;
        int lineCount = 0;
        while (pos < (int)txt.length() && lineCount < max_lines) {
          int lineStart = pos;
          int lineEnd   = min(lineStart + COLS, (int)txt.length());

          // weicher Umbruch am letzten Space
          int breakPos = -1;
          for (int i = lineStart; i < lineEnd; ++i) {
            if (txt[i] == ' ') breakPos = i;
          }

          String out;
          if (lineEnd < (int)txt.length() && breakPos > lineStart) {
            out = txt.substring(lineStart, breakPos);
            pos = breakPos + 1;
          } else {
            out = txt.substring(lineStart, lineEnd);
            pos = lineEnd;
          }

          out.trim();
          if (out.length() == 0) continue;
          lines.add(out);
          lineCount++;
        }

        // Ellipsis an die letzte Zeile, falls noch Resttext übrig
        if (ellipsis_last && pos < (int)txt.length() && lines.size() > 0) {
          String last = lines[lines.size()-1].as<String>();
          if ((int)last.length() >= 3) {
            last = last.substring(0, (int)last.length()-3) + "...";
          } else {
            last += "...";
          }
          lines[lines.size()-1] = last;
        }

        // skaliert rendern
        displayLinesScaled(lines, scale, align);
      }

      mark_display_api_touch();
      JsonDocument out; out["ok"] = true;
      out["scale"] = (int)scale;
      out["cols"]  = (int)COLS;
      send_ok(req, out);
    }
  );

  // ---------- /display/rotate ----------
  server.on("/display/rotate", HTTP_POST,
    [](AsyncWebServerRequest* req){},
    nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      JsonDocument doc;
      if (deserializeJson(doc, data, len)) { send_err(req, 400, "bad_json"); return; }

      int deg = doc["deg"].is<int>() ? (int)doc["deg"] : 0;  // 0/90/180/270
      if (!ensureOledReady()) { send_err(req, 503, "oled_offline"); return; }

      bool ok = displaySetRotation(deg);
      if (!ok) { send_err(req, 500, "rotate_failed"); return; }

      mark_display_api_touch();
      JsonDocument out; out["ok"] = true; out["deg"] = deg;
      send_ok(req, out);
    }
  );


  // ---------- /display/status ----------
  server.on("/display/status", HTTP_GET, [](AsyncWebServerRequest* req){
    JsonDocument out;
    out["powered"]          = s_dsp_powered;
    out["wake_on_activity"] = CFG.DISPLAY_WAKE_ON_ACTIVITY;
    out["auto_off_ms"]      = CFG.DISPLAY_AUTO_OFF_MS;
    out["last_api_ms"]      = (int)s_dsp_last_api_ms;
    out["uptime_ms"]        = (int)millis();
    send_ok(req, out);
  });
}
