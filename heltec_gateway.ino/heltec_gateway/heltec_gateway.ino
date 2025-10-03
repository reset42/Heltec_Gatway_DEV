// heltec_gateway.ino — Main TU

#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>   // <— nötig, weil wir AsyncWebServer server(80) hier definieren
#include "esp_log.h"

#include "app.h"           // Deklarationen: CFG, saveConfig(), loadConfig(), startWiFi()
#include "hal_if.h"        // HAL: radio/display Pins, hal_setup/loop
#include "app_display.h"   // OLED-API
#include "app_lora.h"      // LoRa-API
#include "routes.hpp"      // <— NEU: modularer Routen-Aggregator
#include "serial_api.h"   // <— hinzufügen

// ---------- Globale Instanzen, nur HIER definieren ----------
AsyncWebServer server(80);
SemaphoreHandle_t dispMutex = nullptr;

// ---------- WiFi ----------
void startWiFi() {   // <— NICHT static, passt zu app.h
  WiFi.setHostname(CFG.WIFI_HOSTNAME.c_str());

  if (CFG.WIFI_AP_ENABLE) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(CFG.WIFI_AP_SSID.c_str(), CFG.WIFI_AP_PSK.c_str());
  } else {
    WiFi.mode(WIFI_STA);
    WiFi.begin(CFG.STA_SSID.c_str(), CFG.STA_PSK.c_str());
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
      delay(100);
    }
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.mode(WIFI_AP);
      WiFi.softAP(CFG.WIFI_AP_SSID.c_str(), CFG.WIFI_AP_PSK.c_str());
      CFG.WIFI_AP_ENABLE = true;
    }
  }

  if (MDNS.begin(CFG.WIFI_HOSTNAME.c_str())) {
    MDNS.addService("http", "tcp", 80);
  }
}

// ---------- setup/loop ----------
void setup() {
  // i2c.master-Logs drosseln (ESP-IDF)
  esp_log_level_set("i2c.master", ESP_LOG_ERROR);

  // HW einschalten (VEXT/OLED Reset/SPI etc.)
  hal_setup();

  if (!LittleFS.begin()) {
    LittleFS.begin(true);  // format-on-fail
  }

  // Konfiguration laden und Netzwerk starten
  loadConfig();
  startWiFi();
  startSerialApi();
  // Display-Mutex für Thread-Sicherheit
  dispMutex = xSemaphoreCreateMutex();

  // OLED Statusseite
  displayPower(true);
  displayStatus();

  // LoRa init & RX-Task
  loraBegin();
  startLoraTask();

  // REST-Routen + Webroot
  setupRoutes();
  server.begin();
}

void loop() {
  hal_loop();
  displayAutoOffCheck();
}

/*
 * WICHTIG:
 * - Hier KEINE Definitionen von:
 *     AppConfig CFG;
 *     const char* CONFIG_PATH;
 *     bool saveConfig(), bool loadConfig();
 *     String ipToStr(IPAddress)
 *   Diese sind in den Modulen implementiert.
 */
