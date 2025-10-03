#pragma once
#include <ESPAsyncWebServer.h>

// Registriert /selftest und /config/reset
void register_system_routes(AsyncWebServer& server);
