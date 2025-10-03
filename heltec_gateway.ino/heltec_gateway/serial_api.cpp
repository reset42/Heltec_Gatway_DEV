// serial_api.cpp
#include <Arduino.h>
#include <ArduinoJson.h>
#include <mbedtls/sha256.h>

#include "app.h"
#include "app_display.h"
#include "app_lora.h"
#include "http_json.hpp"
#include "serial_api.h"

// ---------------------------------------------------------
// Canonical JSON + MAC (lokal, um Abhängigkeiten zu vermeiden)
// ---------------------------------------------------------
static void writeJsonStringEscaped(const char* s, Print& out) {
  out.print('\"');
  for (const char* p = s; *p; ++p) {
    char c = *p;
    switch (c) {
      case '\\': out.print("\\\\"); break;
      case '\"': out.print("\\\""); break;
      case '\b': out.print("\\b");  break;
      case '\f': out.print("\\f");  break;
      case '\n': out.print("\\n");  break;
      case '\r': out.print("\\r");  break;
      case '\t': out.print("\\t");  break;
      default:
        if ((uint8_t)c < 0x20) { char buf[7]; snprintf(buf, sizeof(buf), "\\u%04x", c); out.print(buf); }
        else out.print(c);
    }
  }
  out.print('\"');
}

static void serializeCanonical(JsonVariantConst v, Print& out); // fwd

static void serializeCanonicalObject(JsonObjectConst obj, Print& out) {
  // keys alphabetisch sortieren
  std::vector<String> keys;
  keys.reserve(obj.size());
  for (JsonPairConst kv : obj) keys.emplace_back(kv.key().c_str());
  std::sort(keys.begin(), keys.end(), [](const String& a, const String& b){ return a < b; });

  out.print('{');
  for (size_t i=0; i<keys.size(); ++i) {
    if (i) out.print(',');
    writeJsonStringEscaped(keys[i].c_str(), out);
    out.print(':');
    serializeCanonical(obj[keys[i]], out);
  }
  out.print('}');
}

static void serializeCanonicalArray(JsonArrayConst arr, Print& out) {
  out.print('[');
  bool first = true;
  for (JsonVariantConst v : arr) {
    if (!first) out.print(',');
    first = false;
    serializeCanonical(v, out);
  }
  out.print(']');
}

static void serializeCanonical(JsonVariantConst v, Print& out) {
  if (v.is<JsonObjectConst>()) { serializeCanonicalObject(v.as<JsonObjectConst>(), out); return; }
  if (v.is<JsonArrayConst>())  { serializeCanonicalArray(v.as<JsonArrayConst>(), out);  return; }
  // Zahlen/Strings/Bools/Null direkt
  serializeJson(v, out);
}

struct StringWriter : public Print {
  String& s; explicit StringWriter(String& _s): s(_s) {}
  size_t write(uint8_t c) override { s += (char)c; return 1; }
  size_t write(const uint8_t* b, size_t sz) override { for (size_t i=0;i<sz;i++) s += (char)b[i]; return sz; }
};

static String sha256_hex8(const String& s) {
  unsigned char digest[32];
  mbedtls_sha256(reinterpret_cast<const unsigned char*>(s.c_str()), s.length(), digest, 0);
  char hex[9];
  for (int i = 0; i < 4; ++i) sprintf(hex + 2*i, "%02x", digest[i]);
  hex[8] = 0;
  return String(hex);
}

static String make_mac_eventbus_local(const String& psk, const char* t, const char* topic, JsonVariantConst pl) {
  if (!psk.length() || !t || !topic) return String();
  String plCanon; { StringWriter w(plCanon); serializeCanonical(pl, w); }
  String pre = psk + String(t) + "|" + String(topic) + "|" + plCanon;
  return sha256_hex8(pre);
}

// ---------------------------------------------------------
// Senden eines Frames an die Watch (Serial-Gateway nutzt
// denselben Weg wie die REST-Route /send_to/watch)
// ---------------------------------------------------------
static void do_send_to_watch(JsonDocument& out, JsonVariantConst pl) {
  // pl in ein übertragbares Frame einbetten
  JsonDocument frame;
  // Zwei Modi unterstützen:
  // 1) volles Kommando { "t":"cmd", "topic":"...", "pl":{...} }
  // 2) Kurzform       { "topic":"...", "pl":{...} }  -> wir setzen t="cmd"
  const char* topicIn = nullptr;
  if (pl["topic"].is<const char*>()) topicIn = pl["topic"].as<const char*>();

  frame["t"]     = pl["t"].is<const char*>() ? pl["t"].as<const char*>() : "cmd";
  frame["topic"] = topicIn ? topicIn : "";
  if (pl["pl"].is<JsonVariantConst>()) frame["pl"] = pl["pl"];
  else frame["pl"] = pl;  // falls direkt die Payload kam

  // MAC anhängen, wenn PSK gesetzt
  if (CFG.EVENTBUS_PSK.length()) {
    const char* t     = frame["t"].as<const char*>();
    const char* topic = frame["topic"].as<const char*>();
    JsonVariantConst plc = frame["pl"];
    String mac = make_mac_eventbus_local(CFG.EVENTBUS_PSK, t, topic, plc);
    if (mac.length()) frame["mac"] = mac;
  }

  // erwartete ACK/RESP Felder für spätere Auswertung
  int expectSeq = -1, expectId = -1;
  if (frame["pl"]["seq"].is<int>()) expectSeq = frame["pl"]["seq"].as<int>();
  if (frame["pl"]["id"].is<int>())  expectId  = frame["pl"]["id"].as<int>();

  String payload;
  serializeJson(frame, payload);

  int st = loraSafeTransmit(payload);
  if (st != 0) { // RadioLib: 0 == OK
    out["ok"]  = false;
    out["err"] = "lora_tx_fail";
    return;
  }

  out["ok"]          = true;
  out["tx_len"]      = (int)payload.length();
  out["expect_seq"]  = expectSeq;
  out["expect_id"]   = expectId;
  out["hint"]        = "/watch/status für ACK/RESP pollen";
}

// ---------------------------------------------------------
// Großtext auf dem OLED (zentriert). Json v7-konform.
// ---------------------------------------------------------
static void do_display_bigtext(JsonDocument& out, const char* s) {
  if (!s) s = "Hello";
  // Einzeilige Darstellung vorbereiten
  JsonArray lines = out["lines"].to<JsonArray>();
  lines.clear();
  lines.add(s);
  // ArduinoJson v7: JsonArray -> JsonArrayConst-View
  JsonArrayConst linesConst = lines;
  displayLines(linesConst, String("center"));
  out["ok"] = true;
}

// ---------------------------------------------------------
// Serial-Dispatcher: verarbeitet JSON-Zeilen von USB-CDC/UART
// ---------------------------------------------------------
void serial_api_handle(const String& line) {
  // Erwartet eine JSON-Zeile. Beispiele:
  // {"cmd":"display.bigtext","text":"Hi"}
  // {"cmd":"send_to.watch","topic":"nav","pl":{"seq":1,"screen":"panel_diag"}}

  JsonDocument in;
  DeserializationError err = deserializeJson(in, line);
  JsonDocument out;

  if (err) {
    out["ok"]  = false;
    out["err"] = "bad_json";
    String resp; serializeJson(out, resp);
    Serial.println(resp);
    return;
  }

  const char* cmd = in["cmd"].is<const char*>() ? in["cmd"].as<const char*>() : "";

  if (!strcmp(cmd, "display.bigtext")) {
    const char* txt = in["text"].is<const char*>() ? in["text"].as<const char*>() : "Hello";
    do_display_bigtext(out, txt);

  } else if (!strcmp(cmd, "send_to.watch")) {
    JsonDocument tmp; tmp.set(in);
    do_send_to_watch(out, tmp.as<JsonVariantConst>());

  } else {
    out["ok"]  = false;
    out["err"] = "unknown_cmd";
  }

  String resp; serializeJson(out, resp);
  Serial.println(resp);
}

// ---------------------------------------------------------
// Hintergrund-Task: liest Zeilen von Serial und ruft Handler.
// ---------------------------------------------------------
static void serial_api_task(void*) {
  String buf;
  buf.reserve(512);
  for (;;) {
    while (Serial.available() > 0) {
      int c = Serial.read();
      if (c < 0) break;
      char ch = (char)c;
      if (ch == '\r') continue;
      if (ch == '\n') {
        String line = buf;
        buf = "";
        line.trim();
        if (line.length()) {
          serial_api_handle(line);
        }
      } else {
        if (buf.length() < 1024) buf += ch; // simple guard
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void startSerialApi() {
  // USB-CDC kann mehrfach begin() abbekommen; guard:
  static bool started = false;
  if (started) return;
  started = true;

  Serial.begin(115200);
  // kleinen Moment geben, bis die Host-Seite connected
  delay(50);

  // Task auf Core 0 (damit WLAN/AsyncWebServer auf Core 1 frei bleibt)
  xTaskCreatePinnedToCore(
    serial_api_task,
    "serial_api",
    4096,
    nullptr,
    1,
    nullptr,
    0
  );
}
