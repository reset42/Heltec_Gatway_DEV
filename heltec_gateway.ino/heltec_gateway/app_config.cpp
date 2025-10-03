// app_config.cpp
#include "app_config.h"
#include <LittleFS.h>

AppConfig CFG;
const char* CONFIG_PATH = "/config.json";

bool saveConfig() {
  JsonDocument doc;
  doc["WIFI_AP_ENABLE"] = CFG.WIFI_AP_ENABLE;
  doc["WIFI_AP_SSID"]   = CFG.WIFI_AP_SSID;
  doc["WIFI_AP_PSK"]    = CFG.WIFI_AP_PSK;
  doc["WIFI_HOSTNAME"]  = CFG.WIFI_HOSTNAME;
  doc["STA_SSID"]       = CFG.STA_SSID;
  doc["STA_PSK"]        = CFG.STA_PSK;
  doc["LORA_FREQ"]      = CFG.LORA_FREQ_MHZ;
  doc["LORA_BW"]        = CFG.LORA_BW_KHZ;
  doc["LORA_SF"]        = CFG.LORA_SF;
  doc["LORA_CR"]        = CFG.LORA_CR;
  doc["LORA_PREAMBLE"]  = CFG.LORA_PREAMBLE;
  doc["LORA_PWR"]       = CFG.LORA_PWR_DBM;
  doc["AUTO_PING_ENABLE"] = CFG.AUTO_PING_ENABLE;
  doc["WEB_API_TIMEOUT_MS"] = CFG.WEB_API_TIMEOUT_MS;
  doc["DISPLAY_WAKE_ON_ACTIVITY"] = CFG.DISPLAY_WAKE_ON_ACTIVITY;
  doc["DISPLAY_AUTO_OFF_MS"] = CFG.DISPLAY_AUTO_OFF_MS;
  doc["EVENTBUS_PSK"]  = CFG.EVENTBUS_PSK;

  File f = LittleFS.open(CONFIG_PATH, "w");
  if (!f) return false;
  bool ok = (serializeJson(doc, f) > 0);
  f.close();
  return ok;
}

bool loadConfig() {
  if (!LittleFS.exists(CONFIG_PATH)) return saveConfig();
  File f = LittleFS.open(CONFIG_PATH, "r");
  if (!f) return false;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return false;

  if (doc["WIFI_AP_ENABLE"].is<bool>())        CFG.WIFI_AP_ENABLE = doc["WIFI_AP_ENABLE"].as<bool>();
  if (doc["WIFI_AP_SSID"].is<const char*>())   CFG.WIFI_AP_SSID   = doc["WIFI_AP_SSID"].as<const char*>();
  if (doc["WIFI_AP_PSK"].is<const char*>())    CFG.WIFI_AP_PSK    = doc["WIFI_AP_PSK"].as<const char*>();
  if (doc["WIFI_HOSTNAME"].is<const char*>())  CFG.WIFI_HOSTNAME  = doc["WIFI_HOSTNAME"].as<const char*>();
  if (doc["STA_SSID"].is<const char*>())       CFG.STA_SSID       = doc["STA_SSID"].as<const char*>();
  if (doc["STA_PSK"].is<const char*>())        CFG.STA_PSK        = doc["STA_PSK"].as<const char*>();

  if (doc["LORA_FREQ"].is<float>())            CFG.LORA_FREQ_MHZ  = doc["LORA_FREQ"].as<float>();
  if (doc["LORA_BW"].is<float>())              CFG.LORA_BW_KHZ    = doc["LORA_BW"].as<float>();
  if (doc["LORA_SF"].is<int>())                CFG.LORA_SF        = doc["LORA_SF"].as<int>();
  if (doc["LORA_CR"].is<int>())                CFG.LORA_CR        = doc["LORA_CR"].as<int>();
  if (doc["LORA_PREAMBLE"].is<int>())          CFG.LORA_PREAMBLE  = doc["LORA_PREAMBLE"].as<int>();
  if (doc["LORA_PWR"].is<int>())               CFG.LORA_PWR_DBM   = doc["LORA_PWR"].as<int>();

  if (doc["AUTO_PING_ENABLE"].is<bool>())      CFG.AUTO_PING_ENABLE = doc["AUTO_PING_ENABLE"].as<bool>();
  if (doc["WEB_API_TIMEOUT_MS"].is<int>())     CFG.WEB_API_TIMEOUT_MS = doc["WEB_API_TIMEOUT_MS"].as<int>();
  if (doc["DISPLAY_WAKE_ON_ACTIVITY"].is<bool>()) CFG.DISPLAY_WAKE_ON_ACTIVITY = doc["DISPLAY_WAKE_ON_ACTIVITY"].as<bool>();
  if (doc["DISPLAY_AUTO_OFF_MS"].is<int>())    CFG.DISPLAY_AUTO_OFF_MS = doc["DISPLAY_AUTO_OFF_MS"].as<int>();
  if (doc["EVENTBUS_PSK"].is<const char*>())   CFG.EVENTBUS_PSK   = doc["EVENTBUS_PSK"].as<const char*>();

  return true;
}
