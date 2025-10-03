#pragma once
#include <ESPAsyncWebServer.h>

void register_system_routes(AsyncWebServer& server);
void register_config_routes(AsyncWebServer& server);
void register_wifi_routes(AsyncWebServer& server);
void register_display_routes(AsyncWebServer& server);
void register_fs_routes(AsyncWebServer& server);
void register_watch_routes(AsyncWebServer& server);

// NEW:
void register_lora_routes(AsyncWebServer& server);

// glue
void setupRoutes();
