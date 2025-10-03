// routes_health.h
#pragma once
#include <ESPAsyncWebServer.h>
void setupRoutesHealth(AsyncWebServer& server);
// Optionaler Wrapper im gleichen Header:
inline void register_health_routes(AsyncWebServer& s) { setupRoutesHealth(s); }