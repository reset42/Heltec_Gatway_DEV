// routes_watch.cpp — HTTP-Brücke zur Watch (send_to/watch, ping, echo, status)
// Kompatibel zu ArduinoJson v7+, ESPAsyncWebServer, AsyncJson

#include "routes_watch.h"
#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <AsyncJson.h>
#include <ArduinoJson.h>

#include "app.h"
#include "app_lora.h"
#include "hal_if.h"          // RadioLib.h / RADIOLIB_ERR_NONE
#include "http_json.hpp"     // send_ok(req, doc) / send_err(req, code, msg)
#include "json_canonical.h"  // makeMacInto(JsonDocument&, psk)

// ---- Status-Globals aus dem LoRa-Stack --------------------------------------
extern volatile int32_t   g_lastAckSeq;
extern volatile bool      g_lastAckOk;
extern volatile uint32_t  g_lastAckAt;

extern volatile int32_t   g_lastRespId;
extern String             g_lastRespPayload;
extern volatile uint32_t  g_lastRespAt;

// NEU: Pegel
extern volatile float     g_lastAckRssi;
extern volatile float     g_lastAckSnr;
extern volatile float     g_lastRespRssi;
extern volatile float     g_lastRespSnr;

// -----------------------------------------------------------------------------
// Helper: TX mit optionaler Expect-Logik (ACK/RESP)
// -----------------------------------------------------------------------------
static bool lora_send_with_expect(JsonDocument& out, int expectSeq, int expectId, String* frameOut) {
  if (expectSeq >= 0) { g_lastAckSeq = -1; g_lastAckOk = false; g_lastAckAt = 0; g_lastAckRssi = NAN; g_lastAckSnr = NAN; }
  if (expectId  >= 0) { g_lastRespId = -1; g_lastRespPayload = ""; g_lastRespAt = 0; g_lastRespRssi = NAN; g_lastRespSnr = NAN; }

  String frame = out["frame"].as<String>();   // nicht-const: loraSafeTransmit(String&)
  const int st = loraSafeTransmit(frame);     // respektiert intern Quiet-Window/IFG
  if (frameOut) *frameOut = frame;
  return (st == RADIOLIB_ERR_NONE);
}

// -----------------------------------------------------------------------------
// Kleine Hilfen (Mapping Serial-Kurzform → Vollformat)
// -----------------------------------------------------------------------------
static void normalize_cmd_to_t(JsonDocument& doc) {
  if (!doc["t"].is<const char*>() && doc["cmd"].is<const char*>()) {
    const char* c = doc["cmd"].as<const char*>();
    if (c && strcmp(c, "send_to.watch") == 0) {
      doc["t"] = "cmd";
    }
  }
}

static void normalize_nav_alias(JsonDocument& doc) {
  if (!doc["topic"].is<const char*>()) return;
  const char* topic = doc["topic"].as<const char*>();
  if (!topic || strcmp(topic, "nav") != 0) return;
  if (!doc["pl"].is<JsonObject>()) return;

  JsonObject pl = doc["pl"].as<JsonObject>();
  if (!pl["alias"].is<const char*>() && pl["screen"].is<const char*>()) {
    // Komfort: "screen" (Serial) → "alias" (EventBus)
    pl["alias"] = pl["screen"].as<const char*>();
  }
}

// -----------------------------------------------------------------------------
// /send_to/watch — akzeptiert Serial-Kurzform und EventBus-Vollformat
// Body Beispiele:
//   {"cmd":"send_to.watch","topic":"nav","pl":{"seq":101,"screen":"panel_diag"}}
//   {"t":"cmd","topic":"q","ack":true,"pl":{"id":1002,"key":"radio.lora.modem"},"v":1}
//   {"t":"cmd","topic":"q","pl":{"id":2001,"key":"radio.lora.modem"},"v":1,"wait_ms":800}
// -----------------------------------------------------------------------------
static void handle_send_to_watch(AsyncWebServerRequest* req, JsonVariant& json) {
  if (!json.is<JsonObject>()) { send_err(req, 400, "invalid_json"); return; }

  // Robust: JsonVariant → String → eigenes Document (mit Reserve)
  const size_t est = measureJson(json);
  String tmp; tmp.reserve(est + 16);
  serializeJson(json, tmp);

  DynamicJsonDocument frame(est + 512);
  DeserializationError e = deserializeJson(frame, tmp);
  if (e) { send_err(req, 400, "deserialize_failed"); return; }

  // Serial-Kurzform tolerieren
  normalize_cmd_to_t(frame);
  normalize_nav_alias(frame);

  // Defaults
  if (!frame["v"].is<int>()) frame["v"] = 1;

  // Pflichtfelder prüfen (nach Normalisierung)
  if (!frame["t"].is<const char*>() ||
      !frame["topic"].is<const char*>() ||
      !frame["pl"].is<JsonObject>()) {
    send_err(req, 400, "missing_fields"); // need: t, topic, pl
    return;
  }

  // Expect-Parameter (ACK/RESP) ableiten
  const char* topic = frame["topic"].as<const char*>();
  JsonObject pl     = frame["pl"].as<JsonObject>();
  const bool wantAck = frame["ack"] | false;

  int expectSeq = pl["seq"].is<int>() ? (int)pl["seq"] : -1;
  int expectId  = pl["id"].is<int>()  ? (int)pl["id"]  : -1;

  if (topic && strcmp(topic, "q") == 0 && expectId < 0 && pl["id"].is<int>()) {
    expectId = (int)pl["id"];
  }
  if (!wantAck) expectSeq = -1;

  // MAC serverseitig ergänzen, falls PSK aktiv und keine mac mitgeliefert
  if (CFG.EVENTBUS_PSK.length() && !frame["mac"].is<const char*>()) {
    makeMacInto(frame, CFG.EVENTBUS_PSK);   // über kanonisiertes Frame
  }

  // Senden
  DynamicJsonDocument out(512);
  out["frame"] = frame.as<JsonVariant>();   // final gesendetes Frame (Trace)

  String frameStr;
  bool ok = lora_send_with_expect(out, expectSeq, expectId, &frameStr);
  if (!ok) { send_err(req, 500, "lora_tx_fail"); return; }

  out["ok"]     = true;
  out["sent"]   = true;
  out["tx_len"] = (int)frameStr.length();
  if (expectSeq >= 0) out["expect_seq"] = expectSeq;
  if (expectId  >= 0) out["expect_id"]  = expectId;

  // --- Inline warten auf ACK/RESP (optional) ---------------------------------
  const uint32_t waitMs = frame["wait_ms"].is<int>() ? (uint32_t)frame["wait_ms"].as<int>() : 0;
  if (waitMs > 0 && (expectId >= 0 || expectSeq >= 0)) {
    const uint32_t t0 = millis();
    bool gotAck = false, gotResp = false;

    while ((millis() - t0) < waitMs) {
      // RESP (q/resp)?
      if (!gotResp && expectId >= 0 && g_lastRespId == expectId && g_lastRespAt >= t0) {
        gotResp = true;
        JsonObject r = out["resp"].to<JsonObject>();
        r["id"]     = (int)g_lastRespId;
        r["at_ms"]  = (int)g_lastRespAt;
        r["age_ms"] = (int)(millis() - g_lastRespAt);
        if (g_lastRespPayload.length()) r["payload_str"] = g_lastRespPayload;
        if (!isnan(g_lastRespRssi)) r["rssi"] = g_lastRespRssi;
        if (!isnan(g_lastRespSnr))  r["snr"]  = g_lastRespSnr;
      }
      // ACK?
      if (!gotAck && expectSeq >= 0 && g_lastAckSeq == expectSeq && g_lastAckAt >= t0) {
        gotAck = true;
        JsonObject a = out["ack"].to<JsonObject>();
        a["seq"]     = (int)g_lastAckSeq;
        a["ok"]      = g_lastAckOk;
        a["at_ms"]   = (int)g_lastAckAt;
        a["age_ms"]  = (int)(millis() - g_lastAckAt);
        if (!isnan(g_lastAckRssi)) a["rssi"] = g_lastAckRssi;
        if (!isnan(g_lastAckSnr))  a["snr"]  = g_lastAckSnr;
      }
      if ((expectId < 0 || gotResp) && (expectSeq < 0 || gotAck)) break;
      delay(1);
    }
    out["wait_ms"]    = (int)waitMs;
    out["wait_timed"] = !((expectId < 0 || gotResp) && (expectSeq < 0 || gotAck));
  }

  send_ok(req, out);
}

// -----------------------------------------------------------------------------
// /watch/ping — Body optional: {"seq":<int>}; sendet cmd/ping mit seq/ts
// -----------------------------------------------------------------------------
static void handle_watch_ping(AsyncWebServerRequest* req, uint8_t* data, size_t len) {
  DynamicJsonDocument in(256);
  if (deserializeJson(in, data, len)) { send_err(req, 400, "bad_json"); return; }

  const int seq = in["seq"].is<int>() ? (int)in["seq"] : 1;

  DynamicJsonDocument frame(256);
  frame["v"]     = 1;
  frame["t"]     = "cmd";
  frame["topic"] = "ping";
  {
    JsonObject pl = frame["pl"].to<JsonObject>();
    pl["seq"] = seq;
    pl["ts"]  = (int)millis();
  }

  if (CFG.EVENTBUS_PSK.length()) makeMacInto(frame, CFG.EVENTBUS_PSK);

  DynamicJsonDocument out(384);
  out["frame"] = frame.as<JsonVariant>();

  String frameStr;
  const int expectSeq = seq, expectId = -1;
  bool ok = lora_send_with_expect(out, expectSeq, expectId, &frameStr);
  if (!ok) { send_err(req, 500, "lora_tx_fail"); return; }

  out["ok"]         = true;
  out["tx_len"]     = (int)frameStr.length();
  out["expect_seq"] = expectSeq;
  send_ok(req, out);
}

// -----------------------------------------------------------------------------
// /watch/echo — Body: {"seq":<int>,"id":<int>,"payload":<json>}
// -----------------------------------------------------------------------------
static void handle_watch_echo(AsyncWebServerRequest* req, uint8_t* data, size_t len) {
  DynamicJsonDocument in(512);
  if (deserializeJson(in, data, len)) { send_err(req, 400, "bad_json"); return; }

  const int seq = in["seq"].is<int>() ? (int)in["seq"] : 1;
  const int id  = in["id"].is<int>()  ? (int)in["id"]  : 1;

  DynamicJsonDocument frame(768);
  frame["v"]     = 1;
  frame["t"]     = "cmd";
  frame["topic"] = "echo";
  {
    JsonObject pl = frame["pl"].to<JsonObject>();
    pl["seq"] = seq;
    pl["id"]  = id;
    if (in["payload"].is<JsonVariantConst>()) {
      pl["payload"] = in["payload"];
    }
  }

  if (CFG.EVENTBUS_PSK.length()) makeMacInto(frame, CFG.EVENTBUS_PSK);

  DynamicJsonDocument out(512);
  out["frame"] = frame.as<JsonVariant>();

  String frameStr;
  const int expectSeq = seq, expectId = id;
  bool ok = lora_send_with_expect(out, expectSeq, expectId, &frameStr);
  if (!ok) { send_err(req, 500, "lora_tx_fail"); return; }

  out["ok"]         = true;
  out["tx_len"]     = (int)frameStr.length();
  out["expect_seq"] = expectSeq;
  out["expect_id"]  = expectId;
  send_ok(req, out);
}

// -----------------------------------------------------------------------------
// Registrierung
// -----------------------------------------------------------------------------
void register_watch_routes(AsyncWebServer& server) {
  // CORS-Preflights (optional)
  server.on("/send_to/watch", HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });
  server.on("/watch/ping",    HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });
  server.on("/watch/echo",    HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });
  server.on("/watch/status",  HTTP_OPTIONS, [](AsyncWebServerRequest* req){ req->send(204); });

  // JSON-POSTs
  {
    auto* h = new AsyncCallbackJsonWebHandler("/send_to/watch",
      [](AsyncWebServerRequest* req, JsonVariant& json){
        handle_send_to_watch(req, json);
      });
    h->setMethod(HTTP_POST);
    server.addHandler(h);
  }

  server.on("/watch/ping", HTTP_POST,
    [](AsyncWebServerRequest* req){ /* unused */ }, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      handle_watch_ping(req, data, len);
    });

  server.on("/watch/echo", HTTP_POST,
    [](AsyncWebServerRequest* req){ /* unused */ }, nullptr,
    [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
      handle_watch_echo(req, data, len);
    });

  // ---------- /watch/status ----------
  server.on("/watch/status", HTTP_GET, [](AsyncWebServerRequest* req){
    DynamicJsonDocument out(2048);

    // ACK-Teil
    {
      JsonObject ack = out["last_ack"].to<JsonObject>();
      ack["seq"]     = (int)g_lastAckSeq;
      ack["ok"]      = g_lastAckOk;
      ack["at_ms"]   = (int)g_lastAckAt;
      ack["age_ms"]  = (g_lastAckAt ? (int)(millis() - g_lastAckAt) : -1);
      if (!isnan(g_lastAckRssi)) ack["rssi"] = g_lastAckRssi;
      if (!isnan(g_lastAckSnr))  ack["snr"]  = g_lastAckSnr;
    }

    // RESP-Teil
    {
      JsonObject resp = out["last_resp"].to<JsonObject>();
      resp["id"]      = (int)g_lastRespId;
      resp["at_ms"]   = (int)g_lastRespAt;
      resp["age_ms"]  = (g_lastRespAt ? (int)(millis() - g_lastRespAt) : -1);
      if (!isnan(g_lastRespRssi)) resp["rssi"] = g_lastRespRssi;
      if (!isnan(g_lastRespSnr))  resp["snr"]  = g_lastRespSnr;

      if (g_lastRespPayload.length() > 0) {
        // Sicher als String zurückgeben:
        resp["payload_str"] = g_lastRespPayload;

        // Wenn du echtes JSON zurückwillst, diese 4 Zeilen ent-kommentieren:
        /*
        DynamicJsonDocument tmp(1024);
        if (!deserializeJson(tmp, g_lastRespPayload)) {
          resp["payload"] = tmp.as<JsonVariant>();
        } else {
          resp["payload_parse_err"] = true;
        }
        */
      }
    }

    out["ok"]     = true;
    out["uptime"] = (int)millis();

    send_ok(req, out);
  });
}
