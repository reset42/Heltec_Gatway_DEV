#include "routes.hpp"
#include <LittleFS.h>
#include "routes_lora.h"  // <— NEU
#include "routes_health.h"

// Serve /www as webroot with index.html
static void serve_webroot(AsyncWebServer& server) {
  server.serveStatic("/", LittleFS, "/www/").setDefaultFile("index.html");
}

void setupRoutes() {
  extern AsyncWebServer server;

  register_system_routes(server);
  register_config_routes(server);
  register_wifi_routes(server);
  register_display_routes(server);
  register_fs_routes(server);
  register_watch_routes(server);
  register_lora_routes(server);   // <-- NEW
  register_health_routes(server);   // -- NEW

  serve_webroot(server);
}
