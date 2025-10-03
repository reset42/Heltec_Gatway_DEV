// app_wifi.cpp
#include "app_wifi.h"
#include "app_utils.h"

void startWiFi(const AppConfig& cfg) {
  WiFi.setHostname(cfg.WIFI_HOSTNAME.c_str());
  if (cfg.WIFI_AP_ENABLE) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(cfg.WIFI_AP_SSID.c_str(), cfg.WIFI_AP_PSK.c_str());
  } else {
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.STA_SSID.c_str(), cfg.STA_PSK.c_str());
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.mode(WIFI_AP);
      WiFi.softAP(cfg.WIFI_AP_SSID.c_str(), cfg.WIFI_AP_PSK.c_str());
    }
  }
  if (MDNS.begin(cfg.WIFI_HOSTNAME.c_str())) {
    MDNS.addService("http", "tcp", 80);
  }
}
