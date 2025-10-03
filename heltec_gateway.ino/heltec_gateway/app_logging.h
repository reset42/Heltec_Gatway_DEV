// app_logging.h
#pragma once
#include <Arduino.h>

void initLogging();

// Simple convenience logging (eine Nachricht, kein printf-Format)
inline void logi(const char* tag, const String& msg){ Serial.print("[I] "); Serial.print(tag); Serial.print(": "); Serial.println(msg); }
inline void logw(const char* tag, const String& msg){ Serial.print("[W] "); Serial.print(tag); Serial.print(": "); Serial.println(msg); }
inline void loge(const char* tag, const String& msg){ Serial.print("[E] "); Serial.print(tag); Serial.print(": "); Serial.println(msg); }
