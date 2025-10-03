// routes_fs.cpp
#include "routes_fs.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "http_json.hpp"

static String trimItemName(const String& path, const String& fullName) {
  // robust trim für Root + Nicht-Root
  if (path == "/") return fullName.startsWith("/") ? fullName.substring(1) : fullName;
  if (fullName.startsWith(path)) {
    size_t off = path.length();
    if (off < fullName.length() && fullName[off] == '/') ++off;
    return fullName.substring(off);
  }
  return fullName;
}

// -- Hilfsfunktionen für Kopieren ------------------------------------------------

static bool copyFile(const String& from, const String& to, bool overwrite) {
  if (!LittleFS.exists(from)) return false;

  // Quelle muss Datei sein
  File src = LittleFS.open(from, "r");
  if (!src || src.isDirectory()) { src.close(); return false; }

  if (LittleFS.exists(to)) {
    if (!overwrite) { src.close(); return false; }
    LittleFS.remove(to);
  }

  // Zielverzeichnis sicherstellen (einfache Variante: erwartet existiert bereits
  // oder to liegt im Root – für tiefe Pfade kann Frontend vorab mkdir aufrufen)
  File dst = LittleFS.open(to, "w");
  if (!dst) { src.close(); return false; }

  uint8_t buf[1024];
  while (true) {
    size_t r = src.read(buf, sizeof(buf));
    if (r == 0) break;
    size_t w = dst.write(buf, r);
    if (w != r) { src.close(); dst.close(); LittleFS.remove(to); return false; }
  }

  src.close();
  dst.flush();
  dst.close();
  return true;
}

static bool copyDirRecursive(const String& fromDir, const String& toDir, bool overwrite) {
  // Schutz: nicht in sich selbst oder Unterpfad kopieren
  String fromNorm = fromDir;
  String toNorm   = toDir;
  if (!fromNorm.startsWith("/")) fromNorm = "/" + fromNorm;
  if (!toNorm.startsWith("/"))   toNorm   = "/" + toNorm;
  if (toNorm.startsWith(fromNorm + "/") || toNorm == fromNorm) return false;

  // Quelle prüfen
  File src = LittleFS.open(fromNorm, "r");
  if (!src || !src.isDirectory()) { src.close(); return false; }
  src.close();

  // Zielverzeichnis anlegen (ok wenn schon da)
  LittleFS.mkdir(toNorm);

  // durchiterieren
  File dir = LittleFS.open(fromNorm, "r");
  if (!dir || !dir.isDirectory()) { dir.close(); return false; }

  File e = dir.openNextFile();
  while (e) {
    String nameFull = String(e.name());
    String base = trimItemName(fromNorm, nameFull);
    String subFrom = fromNorm + (fromNorm.endsWith("/") ? "" : "/") + base;
    String subTo   = toNorm   + (toNorm.endsWith("/")   ? "" : "/") + base;

    bool ok = false;
    if (e.isDirectory()) {
      e.close(); // schließen, bevor wir rekursiv weiterlaufen
      ok = copyDirRecursive(subFrom, subTo, overwrite);
    } else {
      // Datei
      e.close();
      ok = copyFile(subFrom, subTo, overwrite);
    }
    if (!ok) { dir.close(); return false; }
    e = dir.openNextFile();
  }
  dir.close();
  return true;
}

static bool fs_copy(const String& from, const String& to, bool overwrite) {
  if (!LittleFS.exists(from)) return false;

  File f = LittleFS.open(from, "r");
  if (!f) return false;

  bool ok = false;
  if (f.isDirectory()) {
    f.close();
    ok = copyDirRecursive(from, to, overwrite);
  } else {
    f.close();
    ok = copyFile(from, to, overwrite);
  }
  return ok;
}

// -- Routen ----------------------------------------------------------------------

void register_fs_routes(AsyncWebServer& server) {
  // GET /fs/list
  server.on("/fs/list", HTTP_GET, [](AsyncWebServerRequest* req){
    const AsyncWebParameter* qp = req->hasParam("path") ? req->getParam("path") : nullptr;
    String path = qp ? qp->value() : "/";
    if (!path.length()) path = "/";

    JsonDocument doc;
    doc["ok"] = true;
    doc["path"] = path;
    doc["total"] = (int)LittleFS.totalBytes();
    doc["used"]  = (int)LittleFS.usedBytes();

    JsonArray items = doc["items"].to<JsonArray>();
    File root = LittleFS.open(path, "r");
    if (root && root.isDirectory()) {
      File f = root.openNextFile();
      while (f) {
        JsonObject o = items.add<JsonObject>();
        String name = trimItemName(path, String(f.name()));
        o["name"] = name;
        o["size"] = (int)f.size();
        o["dir"]  = f.isDirectory();
        f = root.openNextFile();
      }
    }
    root.close();
    send_ok(req, doc);
  });

  // GET /fs/get
  server.on("/fs/get", HTTP_GET, [](AsyncWebServerRequest* req){
    const AsyncWebParameter* qp = req->hasParam("path") ? req->getParam("path") : nullptr;
    if (!qp) { send_err(req, 400, "missing_path"); return; }
    String path = qp->value();
    if (!LittleFS.exists(path)) { send_err(req, 404, "not_found"); return; }
    req->send(LittleFS, path, String(), true);
  });

  // GET /fs/df  — kompakte Übersicht
  server.on("/fs/df", HTTP_GET, [](AsyncWebServerRequest* req){
    JsonDocument doc;
    int total = (int)LittleFS.totalBytes();
    int used  = (int)LittleFS.usedBytes();
    int freeB = total - used;
    int usedPct = (total > 0) ? (int)((100LL * used) / total) : 0;

    doc["ok"] = true;
    doc["total"] = total;
    doc["used"]  = used;
    doc["free"]  = freeB;
    doc["used_pct"] = usedPct;
    send_ok(req, doc);
  });

  // POST /fs/upload (multipart), path via query oder Formfeld
  static File    __fs_up_file;
  static String  __fs_up_path;

  server.on("/fs/upload", HTTP_POST,
    // onRequest
    [](AsyncWebServerRequest* req){
      if (__fs_up_file) { __fs_up_file.close(); }
      if (!__fs_up_path.length()) { send_err(req, 400, "missing_path"); return; }
      String out = String("{\"ok\":true,\"path\":\"") + __fs_up_path + "\"}";
      __fs_up_path = "";
      req->send(200, "application/json", out);
    },
    // onUpload
    [](AsyncWebServerRequest* req, const String& filename,
      size_t index, uint8_t* data, size_t len, bool final)
    {
      if (index == 0) {
        String path;
        if (req->hasParam("path"))                    path = req->getParam("path")->value();
        else if (req->hasParam("path", true))         path = req->getParam("path", true)->value();
        else                                          path = String("/") + filename;

        if (!path.startsWith("/")) path = "/" + path;
        __fs_up_path = path;

        if (LittleFS.exists(__fs_up_path)) LittleFS.remove(__fs_up_path);
        __fs_up_file = LittleFS.open(__fs_up_path, "w");
        if (!__fs_up_file) { send_err(req, 500, "open_failed"); return; }
      }
      if (__fs_up_file && len > 0) {
        size_t w = __fs_up_file.write(data, len);
        if (w != len) {
          __fs_up_file.close();
          LittleFS.remove(__fs_up_path);
          send_err(req, 500, "write_failed");
          return;
        }
      }
      if (final && __fs_up_file) {
        __fs_up_file.flush();
        __fs_up_file.close();
      }
    },
    // onBody: unused
    nullptr
  );

  // POST /fs/delete
  server.on("/fs/delete", HTTP_POST, [](AsyncWebServerRequest* req){
    req->send(200, "application/json", "{\"ok\":true,\"hint\":\"POST JSON {path,recursive?}\"}");
  }, nullptr, [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
    JsonDocument doc;
    if (deserializeJson(doc, data, len)) { send_err(req, 400, "bad_json"); return; }
    String path = doc["path"].is<const char*>() ? doc["path"].as<const char*>() : "";
    bool recursive = doc["recursive"].is<bool>() ? doc["recursive"].as<bool>() : false;

    bool ok = false;
    if (path.length() && LittleFS.exists(path)) {
      File f = LittleFS.open(path, "r");
      if (f && f.isDirectory()) {
        f.close();
        if (!recursive) ok = LittleFS.rmdir(path);
        else {
          std::function<bool(const String&)> rmrf = [&](const String& p){
            File dir = LittleFS.open(p, "r");
            if (!dir || !dir.isDirectory()) { dir.close(); return LittleFS.remove(p); }
            File e = dir.openNextFile();
            while (e) {
              String full = String(e.name());
              e.close();
              rmrf(full);
              e = dir.openNextFile();
            }
            dir.close();
            return LittleFS.rmdir(p);
          };
          ok = rmrf(path);
        }
      } else {
        if (f) f.close();
        ok = LittleFS.remove(path);
      }
    }
    JsonDocument resp; resp["ok"] = ok;
    send_ok(req, resp);
  });

  // POST /fs/mkdir
  server.on("/fs/mkdir", HTTP_POST, [](AsyncWebServerRequest* req){
    req->send(200, "application/json", "{\"ok\":true,\"hint\":\"POST JSON {path}\"}");
  }, nullptr, [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
    JsonDocument doc;
    if (deserializeJson(doc, data, len)) { send_err(req, 400, "bad_json"); return; }
    String path = doc["path"].is<const char*>() ? doc["path"].as<const char*>() : "";
    bool ok = path.length() ? LittleFS.mkdir(path) : false;
    JsonDocument resp; resp["ok"] = ok;
    send_ok(req, resp);
  });

  // POST /fs/rename
  server.on("/fs/rename", HTTP_POST, [](AsyncWebServerRequest* req){
    req->send(200, "application/json", "{\"ok\":true,\"hint\":\"POST JSON {from,to}\"}");
  }, nullptr, [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
    JsonDocument doc;
    if (deserializeJson(doc, data, len)) { send_err(req, 400, "bad_json"); return; }
    String from = doc["from"].is<const char*>() ? doc["from"].as<const char*>() : "";
    String to   = doc["to"].is<const char*>()   ? doc["to"].as<const char*>()   : "";
    bool ok = (from.length() && to.length()) ? LittleFS.rename(from, to) : false;
    JsonDocument resp; resp["ok"] = ok;
    send_ok(req, resp);
  });

  // POST /fs/cp  — Datei/Ordner kopieren
  server.on("/fs/cp", HTTP_POST, [](AsyncWebServerRequest* req){
    req->send(200, "application/json", "{\"ok\":true,\"hint\":\"POST JSON {from,to,overwrite?}\"}");
  }, nullptr, [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t, size_t){
    JsonDocument doc;
    if (deserializeJson(doc, data, len)) { send_err(req, 400, "bad_json"); return; }
    String from = doc["from"].is<const char*>() ? doc["from"].as<const char*>() : "";
    String to   = doc["to"].is<const char*>()   ? doc["to"].as<const char*>()   : "";
    bool overwrite = doc["overwrite"].is<bool>() ? doc["overwrite"].as<bool>() : false;

    if (!from.length() || !to.length()) { send_err(req, 400, "missing_args"); return; }

    bool ok = fs_copy(from, to, overwrite);
    JsonDocument resp;
    resp["ok"] = ok;
    if (!ok) resp["err"] = "copy_failed";
    send_ok(req, resp);
  });

  // GET /fs/df ist oben
}
