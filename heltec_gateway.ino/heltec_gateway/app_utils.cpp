// app_utils.cpp
#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <mbedtls/sha256.h>
#include <algorithm>
#include <vector>

#include "app_utils.h"

// -------- Utils --------
String ipToStr(IPAddress ip) {
  char b[24];
  snprintf(b, sizeof(b), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  return String(b);
}

// -------- Canonical JSON (nur in dieser TU) --------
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

// Vorwärtsdeklaration, damit Object/Array darauf verweisen können
static void serializeCanonical(JsonVariantConst v, Print& out);

static void serializeCanonicalObject(JsonObjectConst obj, Print& out) {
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
  // Primitive (Number/String/Bool/Null) delegieren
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

String makeMac(const String& psk, const char* t, const char* topic, JsonVariantConst pl) {
  if (!psk.length()) return String();
  String plCanon; { StringWriter w(plCanon); serializeCanonical(pl, w); }
  String pre = psk + String(t) + "|" + String(topic) + "|" + plCanon;
  return sha256_hex8(pre);
}
