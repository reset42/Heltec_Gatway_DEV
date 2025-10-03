#pragma once
#include <ESPAsyncWebServer.h>

// Registriert:
//   GET  /lora/params
//   POST /lora/params
//   GET  /lora/stats
//   POST /lora/flush
void register_lora_routes(AsyncWebServer& server);
