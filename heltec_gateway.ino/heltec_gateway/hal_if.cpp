#include "hal_if.h"

// RadioLib: Module-Objekt für SX1262 auf SPI
static Module g_mod(LORA_SS, LORA_DIO1, LORA_RST, LORA_BUSY, SPI);
SX1262       radio(&g_mod);

// OLED via ThingPulse SSD1306
SSD1306Wire  display(OLED_ADDR, OLED_SDA, OLED_SCL);

void hal_vextPower(bool on) {
  pinMode(VEXT_PIN, OUTPUT);
  // Heltec V3: LOW schaltet 3V3-Peripherie EIN
  digitalWrite(VEXT_PIN, on ? LOW : HIGH);
}

bool hal_setup() {
  // Peripherie-Power
  hal_vextPower(true);
  delay(5);

  // OLED Reset
  pinMode(OLED_RST, OUTPUT);
  digitalWrite(OLED_RST, LOW);  delay(2);
  digitalWrite(OLED_RST, HIGH); delay(2);

  // SPI init mit korrekt gemappten Pins
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);

  // Display minimal initialisieren (Fein-Setup macht app_display)
  display.init();
  display.clear();
  display.display();

  return true;
}

void hal_loop() {
  // derzeit nichts zyklisch zu tun
}
