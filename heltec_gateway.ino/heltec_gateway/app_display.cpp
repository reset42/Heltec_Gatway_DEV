#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <functional>
#include "app.h"
#include "hal_if.h"
#include "app_display.h"

#include <SSD1306Wire.h>
#include <OLEDDisplay.h>       // OLEDDISPLAY_TEXT_ALIGNMENT
#include <OLEDDisplayFonts.h>

// ---- OLED Pins & State (Heltec V3 onboard SSD1306) ----
static const int OLED_VEXT  = 36;  // Vext LDO Control, aktiv LOW (= an)

static bool     g_oledPowered     = false;
static uint32_t g_displayLastOnMs = 0;
static int      s_rot_deg         = 0;   // 0 oder 180 (HW), 90/270 -> derzeit nicht unterstützt

// Instanzen/Globals aus anderen Modulen
extern SSD1306Wire display;
extern SemaphoreHandle_t dispMutex;
extern String ipToStr(IPAddress ip);     // deklariert in app.h

// kleine Helfer
static inline int norm_deg(int deg) {
  int d = (deg % 360 + 360) % 360;
  if (d == 0 || d == 90 || d == 180 || d == 270) return d;
  return 0;
}
static inline OLEDDISPLAY_TEXT_ALIGNMENT toAlign(const String& a) {
  if (a == "right")  return TEXT_ALIGN_RIGHT;
  if (a == "center") return TEXT_ALIGN_CENTER;
  return TEXT_ALIGN_LEFT;
}
static const uint8_t* fontForScale(uint8_t scale) {
  // 1 -> 10px, 2 -> 16px, 3+ -> 24px
  if (scale <= 1) return ArialMT_Plain_10;
  if (scale == 2) return ArialMT_Plain_16;
  return ArialMT_Plain_24;
}
static int fontHeightPx(const uint8_t* f) {
  if (f == ArialMT_Plain_10) return 10;
  if (f == ArialMT_Plain_16) return 16;
  return 24;
}

// ---------- Low-level ----------
static void oledVext(bool on) {
  pinMode(OLED_VEXT, OUTPUT);
  digitalWrite(OLED_VEXT, on ? LOW : HIGH);
}

static void oledResetPulse() {
  pinMode(OLED_RST, OUTPUT);
  digitalWrite(OLED_RST, LOW);  delay(5);
  digitalWrite(OLED_RST, HIGH); delay(5);
}

static void i2cSoftResetBus(int sdaPin, int sclPin) {
  pinMode(sdaPin, INPUT_PULLUP);
  pinMode(sclPin, INPUT_PULLUP);
  delay(2);
  for (int i = 0; i < 9; ++i) {
    pinMode(sclPin, OUTPUT); digitalWrite(sclPin, HIGH); delayMicroseconds(5);
    pinMode(sclPin, INPUT_PULLUP);                       delayMicroseconds(5);
  }
  pinMode(sdaPin, OUTPUT); digitalWrite(sdaPin, HIGH);
  pinMode(sclPin, OUTPUT); digitalWrite(sclPin, HIGH);
  delayMicroseconds(5);
  pinMode(sdaPin, INPUT_PULLUP);
  pinMode(sclPin, INPUT_PULLUP);
  delay(2);
}

static bool i2cDetectDevice(TwoWire &bus, uint8_t addr, int tries = 3) {
  int oks = 0;
  for (int i = 0; i < tries; ++i) {
    bus.beginTransmission(addr);
    uint8_t ec = bus.endTransmission(true);
    if (ec == 0) oks++;
    delay(2);
  }
  return oks == tries;
}

// ---- SSD1306 Kommandos direkt (ohne private sendCommand) --------------------
static inline void ssd1306_cmd(uint8_t cmd) {
  Wire.beginTransmission(OLED_ADDR);
  Wire.write(0x00);      // Control byte: Co=0, D/C#=0 => command stream
  Wire.write(cmd);
  Wire.endTransmission();
}

// ---------- Public API ----------
void displayPower(bool on) {
  if (on) {
    if (!g_oledPowered) {
      oledVext(true);
      delay(30);
      oledResetPulse();

      i2cSoftResetBus(OLED_SDA, OLED_SCL);
      Wire.begin(OLED_SDA, OLED_SCL, 100000);
      Wire.setClock(100000);
      delay(10);

      if (!i2cDetectDevice(Wire, OLED_ADDR, 3)) {
        oledVext(false);
        g_oledPowered = false;
        return;
      }

      if (dispMutex) xSemaphoreTake(dispMutex, portMAX_DELAY);
      display.init();
      display.displayOn();
      display.clear();
      display.display();
      if (dispMutex) xSemaphoreGive(dispMutex);

      g_oledPowered = true;

      // nach Init gewünschte Rotation (0/180) erneut setzen
      if (s_rot_deg == 180) {
        if (dispMutex) xSemaphoreTake(dispMutex, portMAX_DELAY);
        // 180°: Seg 127->0, COM 63->0
        ssd1306_cmd(0xA1); // SEGREMAP remap (horizontal invert)
        ssd1306_cmd(0xC8); // COM scan remap (vertical invert)
        display.display();
        if (dispMutex) xSemaphoreGive(dispMutex);
      } else {
        if (dispMutex) xSemaphoreTake(dispMutex, portMAX_DELAY);
        // 0°: normal
        ssd1306_cmd(0xA0); // SEGREMAP normal
        ssd1306_cmd(0xC0); // COM scan normal
        display.display();
        if (dispMutex) xSemaphoreGive(dispMutex);
      }
    } else {
      if (dispMutex) xSemaphoreTake(dispMutex, portMAX_DELAY);
      display.displayOn();
      if (dispMutex) xSemaphoreGive(dispMutex);
    }
    g_displayLastOnMs = millis();
  } else {
    if (dispMutex) xSemaphoreTake(dispMutex, portMAX_DELAY);
    display.displayOff();
    if (dispMutex) xSemaphoreGive(dispMutex);
    oledVext(false);
    g_oledPowered = false;
  }
}

bool ensureOledReady() {
  // Falls aus: einschalten & initialisieren (mit I²C-Detect in displayPower)
  if (!g_oledPowered) displayPower(true);
  if (!g_oledPowered) return false;

  // Soft: nicht hart am I2C-Probe scheitern
  g_displayLastOnMs = millis();
  return true;
}

void displayAutoOffCheck() {
  if (CFG.DISPLAY_AUTO_OFF_MS <= 0) return;
  if (g_oledPowered && (millis() - g_displayLastOnMs) > (uint32_t)CFG.DISPLAY_AUTO_OFF_MS) {
    displayPower(false);
  }
}

static void withDisplayDraw(std::function<void()> drawer) {
  if (!ensureOledReady()) return;
  if (dispMutex) xSemaphoreTake(dispMutex, portMAX_DELAY);
  drawer();
  display.display();                    // direkte Ausgabe (HW rotiert 0/180)
  if (dispMutex) xSemaphoreGive(dispMutex);
  g_displayLastOnMs = millis();
}

void displayStatus(const char* line2) {
  withDisplayDraw([&]{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_10);
    display.setColor(WHITE);                       // << NEU
    display.drawString(0, 0, "Heltec LoRa Gateway");
    String line1 = (WiFi.getMode()==WIFI_AP) ? "AP: " + WiFi.softAPSSID() : ("WiFi: " + WiFi.SSID());
    IPAddress ip = (WiFi.getMode()==WIFI_AP) ? WiFi.softAPIP() : WiFi.localIP();
    display.drawString(0, 12, line1 + "  IP: " + ipToStr(ip));
    char lbuf[64];
    snprintf(lbuf, sizeof(lbuf), "LoRa %.3f MHz BW%.0f SF%d CR4/%d",
             CFG.LORA_FREQ_MHZ, CFG.LORA_BW_KHZ, CFG.LORA_SF, CFG.LORA_CR);
    display.drawString(0, 24, String(lbuf));
    if (line2) display.drawString(0, 36, line2);
  });
}

void displayLines(JsonArrayConst lines, const String& align) {
  withDisplayDraw([&]{
    display.clear();
    display.setTextAlignment(toAlign(align));
    display.setFont(ArialMT_Plain_10);
    display.setColor(WHITE);                       // << NEU
    int y = 0;
    for (JsonVariantConst v : lines) {
      if (!v.is<const char*>()) continue;
      const char* s = v.as<const char*>();
      display.drawString(0, y, String(s));
      y += 12;                  // 10px Font + 2px leading
      if (y > (display.getHeight() - 10)) break;
    }
  });
}

// =================== Rotation & BigText ======================

// HW-Rotation: 0°/180° korrekt (beide Achsen invertiert für 180°)
bool displaySetRotation(int rot_deg) {
  if (!ensureOledReady()) return false;
  const int d = norm_deg(rot_deg);

  if (d == 0) {
    if (dispMutex) xSemaphoreTake(dispMutex, portMAX_DELAY);
    ssd1306_cmd(0xA0); // SEGREMAP normal
    ssd1306_cmd(0xC0); // COM scan normal
    display.display();
    if (dispMutex) xSemaphoreGive(dispMutex);
    s_rot_deg = 0;
    return true;
  }
  if (d == 180) {
    if (dispMutex) xSemaphoreTake(dispMutex, portMAX_DELAY);
    ssd1306_cmd(0xA1); // SEGREMAP remap (horizontal invert)
    ssd1306_cmd(0xC8); // COM scan remap (vertical invert)
    display.display();
    if (dispMutex) xSemaphoreGive(dispMutex);
    s_rot_deg = 180;
    return true;
  }

  // 90/270 nicht ohne Software-Rotation (eigener Buffer) möglich
  return false;
}

void displayLinesScaled(JsonArrayConst lines, uint8_t scale, const String& align) {
  const uint8_t* font = fontForScale(scale);
  const int h = fontHeightPx(font);

  withDisplayDraw([&]{
    display.clear();
    display.setFont(font);
    display.setTextAlignment(toAlign(align));
    display.setColor(WHITE);                     // << NEU

    int y = 0;
    const int H = display.getHeight();
    for (JsonVariantConst v : lines) {
      String s = v.as<String>();
      int x = 0;
      if (align == "center") x = display.getWidth() / 2;
      else if (align == "right") x = display.getWidth();
      else x = 0;

      display.drawString(x, y, s);
      y += h;
      if (y >= H) break;
    }
  });
}

void displayBigText(const String& text, uint8_t scale, const String& align) {
  const uint8_t* font = fontForScale(scale);
  const int h  = fontHeightPx(font);
  const int W  = display.getWidth();
  const int H  = display.getHeight();

  withDisplayDraw([&]{
    display.clear();
    display.setFont(font);
    display.setColor(WHITE);                     // << NEU

    int strW = display.getStringWidth(text);
    if (strW <= W) {
      // Einzeilig: horizontal ausrichten, vertikal zentrieren
      display.setTextAlignment(toAlign(align));
      int x = (align == "center" ? W/2 : (align == "right" ? W : 0));
      int y = (H - h) / 2;
      if (y < 0) y = 0;
      display.drawString(x, y, text);
    } else {
      // Mehrzeilig: linksbündig mit Pixel-Wrap
      display.setTextAlignment(TEXT_ALIGN_LEFT);

      // grobe Zeilenzahl schätzen und vertikal mittig platzieren
      int lines_est = (strW + (W - 1)) / W;
      int block_h   = lines_est * h;
      int y0        = max(0, (H - block_h) / 2);

      display.drawStringMaxWidth(0, y0, W, text);
    }
  });
}
