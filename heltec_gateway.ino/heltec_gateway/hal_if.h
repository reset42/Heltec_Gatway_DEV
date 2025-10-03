#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>

// --- Pinout Heltec WiFi LoRa 32 V3 (SX1262 + OLED) ---
constexpr uint8_t LORA_SS   = 8;
constexpr uint8_t LORA_SCK  = 9;
constexpr uint8_t LORA_MOSI = 10;
constexpr uint8_t LORA_MISO = 11;
constexpr uint8_t LORA_RST  = 12;
constexpr uint8_t LORA_BUSY = 13;
constexpr uint8_t LORA_DIO1 = 14;

constexpr uint8_t OLED_SDA  = 17;
constexpr uint8_t OLED_SCL  = 18;
constexpr uint8_t OLED_RST  = 21;
constexpr uint8_t VEXT_PIN  = 36;  // LOW = ON
constexpr uint8_t OLED_ADDR = 0x3C;

// --- Globale Peripherieinstanzen ---
extern SX1262       radio;
extern SSD1306Wire  display;

// --- HAL-Lifecycle ---
void hal_vextPower(bool on);
bool hal_setup();
void hal_loop();
