#pragma once
#include <ESPAsyncWebServer.h>

// Registriert alle WiFi-bezogenen Endpoints:
// - GET /wifi/scan
// - GET /wifi/state
// - POST /wifi/connect    {ssid, pwd, save?}
// - POST /wifi/ap         {ssid, pwd, save?}
void register_wifi_routes(AsyncWebServer& server);
