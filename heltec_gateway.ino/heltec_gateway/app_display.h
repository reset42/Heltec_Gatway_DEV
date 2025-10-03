#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

void displayPower(bool on);
bool ensureOledReady();
void displayAutoOffCheck();
void displayStatus(const char* line2 = nullptr);
void displayLines(JsonArrayConst lines, const String& align);
// NEU: Rotation & BigText
// rot: 0, 90, 180, 270  → intern 0..3
// NEU: Rotation & BigText API
// Rotation 0°/180° unterstützt (90/270° wird false zurückgeben)
bool displaySetRotation(int rot_deg);

// Echte große Schrift (Fonts 10/16/24) und Ausrichtung
void displayBigText(const String& text, uint8_t scale = 2, const String& align = "center");

// Mehrzeilig skaliert (für /display/bigtext nach Wrap)
void displayLinesScaled(JsonArrayConst lines, uint8_t scale = 2, const String& align = "left");

