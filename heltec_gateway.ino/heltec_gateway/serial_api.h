#pragma once
#include <Arduino.h>

// Startet das serielle API-Gateway (USB-CDC/UART).
// Liest JSON-Zeilen und antwortet ebenfalls als JSON-Zeile.
void startSerialApi();

// Verarbeitet genau eine JSON-Zeile (wird intern vom Task aufgerufen,
// kann aber auch manuell genutzt werden, z.B. für Tests).
void serial_api_handle(const String& line);
