#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>

// Deklarationen, Implementierung in app_utils.cpp
String ipToStr(IPAddress ip);

// MAC/Signatur für Eventbus-Frames
String makeMac(const String& psk, const char* t, const char* topic, JsonVariantConst pl);
