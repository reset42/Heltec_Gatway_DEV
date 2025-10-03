// app_wifi.h
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include "app_config.h"

void startWiFi(const AppConfig& cfg);
