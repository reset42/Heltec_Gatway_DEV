#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

struct AppConfig {
  bool   WIFI_AP_ENABLE = false;
  String WIFI_AP_SSID   = "LoRa_Bridge";
  String WIFI_AP_PSK    = "LoRa1234";
  String WIFI_HOSTNAME  = "LoRa_Bridge";
  String STA_SSID       = "";
  String STA_PSK        = "";
  float  LORA_FREQ_MHZ  = 869.525;
  float  LORA_BW_KHZ    = 125.0;
  int    LORA_SF        = 7;
  int    LORA_CR        = 5;
  int    LORA_PREAMBLE  = 12;
  int    LORA_PWR_DBM   = 20;
  bool   AUTO_PING_ENABLE = false;
  int    WEB_API_TIMEOUT_MS = 4000;
  bool   DISPLAY_WAKE_ON_ACTIVITY = true;
  int    DISPLAY_AUTO_OFF_MS = 15000;
  String EVENTBUS_PSK   = "";
};

extern AppConfig CFG;
extern const char* CONFIG_PATH;
extern AsyncWebServer server;
extern SemaphoreHandle_t dispMutex;

// shared fns
bool saveConfig();
bool loadConfig();
void startWiFi();
String ipToStr(IPAddress ip);
