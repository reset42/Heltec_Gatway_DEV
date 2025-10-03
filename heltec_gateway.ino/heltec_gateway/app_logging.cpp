// app_logging.cpp
#include "app_logging.h"
extern "C" {
  #include "esp_log.h"
}

void initLogging() {
  // Dämpfe den ESP-IDF-Output runter, damit I2C/RF nicht spammen
  esp_log_level_set("*", ESP_LOG_WARN);
  esp_log_level_set("i2c", ESP_LOG_ERROR);   // i2c Treiber
  // weitere Tags bei Bedarf: "spi", "gpio", ...
  Serial.println("[I] log: ESP-IDF logs set to WARN/ERROR");
}
