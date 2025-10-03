// routes_static.cpp
#include "routes_static.h"
#include <LittleFS.h>

void register_static_routes(AsyncWebServer& server) {
  server.serveStatic("/", LittleFS, "/www/").setDefaultFile("index.html");
}
