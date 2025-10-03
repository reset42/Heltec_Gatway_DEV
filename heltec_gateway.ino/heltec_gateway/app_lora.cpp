// heltec_gateway/app_lora.cpp
#include <Arduino.h>
#include <ArduinoJson.h>

#include "app.h"
#include "app_display.h"
#include "app_lora.h"
#include "hal_if.h"        // bringt 'radio' und RadioLib-Defines

#ifndef RADIOLIB_OR_HALT
#define RADIOLIB_OR_HALT(x) do {               \
  int _st = (x);                                \
  if (_st != RADIOLIB_ERR_NONE) {               \
    Serial.printf("[LoRa] RadioLib err %d @%s:%d\n", _st, __FILE__, __LINE__); \
    return false;                               \
  }                                             \
} while(0)
#endif

// ---------------- TX-Interframe-Gap & Serialisierung ----------------

// IFG leicht erhöhen, um SX1262-BUSY/Recover zu vermeiden
static volatile unsigned long lastTxMs = 0;
static const uint32_t IFG_MS = 140;     // vorher 80 ms

// Mutex, damit kein Doppel-TX aus konkurrierenden Aufrufern passieren kann
static SemaphoreHandle_t s_txMutex = nullptr;

// ---------------- RX/TX-Status & öffentliche Variablen ----------------

String lastRx;

volatile int32_t  g_lastAckSeq = -1;
volatile bool     g_lastAckOk  = false;
volatile uint32_t g_lastAckAt  = 0;

volatile int32_t  g_lastRespId = -1;
String            g_lastRespPayload;
volatile uint32_t g_lastRespAt  = 0;

// NEU: Pegel zum letzten ACK/RESP
volatile float g_lastAckRssi  = NAN;
volatile float g_lastAckSnr   = NAN;
volatile float g_lastRespRssi = NAN;
volatile float g_lastRespSnr  = NAN;

// leichte Stats (Gateway-seitig, letzte Demod-Werte)
static uint32_t s_txCount   = 0;
static uint32_t s_rxCount   = 0;
static int      s_lastTxErr = RADIOLIB_ERR_NONE;
static float    s_lastRssi  = NAN;
static float    s_lastSnr   = NAN;

// ---------------- Initialisierung & Parametrisierung ----------------

bool loraBegin() {
  if (!s_txMutex) s_txMutex = xSemaphoreCreateMutex();

  RADIOLIB_OR_HALT(radio.begin());
  RADIOLIB_OR_HALT(radio.setFrequency(CFG.LORA_FREQ_MHZ));
  RADIOLIB_OR_HALT(radio.setBandwidth(CFG.LORA_BW_KHZ));
  RADIOLIB_OR_HALT(radio.setSpreadingFactor(CFG.LORA_SF));
  RADIOLIB_OR_HALT(radio.setCodingRate(CFG.LORA_CR));
  RADIOLIB_OR_HALT(radio.setPreambleLength(CFG.LORA_PREAMBLE));
  RADIOLIB_OR_HALT(radio.setOutputPower(CFG.LORA_PWR_DBM));
  RADIOLIB_OR_HALT(radio.setSyncWord(0x12));

  // direkt in RX gehen, damit wir Antworten empfangen
  radio.startReceive();
  return true;
}

bool loraApplyParams() {
  int st = RADIOLIB_ERR_NONE;
  if ((st = radio.setFrequency(CFG.LORA_FREQ_MHZ))      != RADIOLIB_ERR_NONE) return false;
  if ((st = radio.setBandwidth(CFG.LORA_BW_KHZ))        != RADIOLIB_ERR_NONE) return false;
  if ((st = radio.setSpreadingFactor(CFG.LORA_SF))      != RADIOLIB_ERR_NONE) return false;
  if ((st = radio.setCodingRate(CFG.LORA_CR))           != RADIOLIB_ERR_NONE) return false;
  if ((st = radio.setPreambleLength(CFG.LORA_PREAMBLE)) != RADIOLIB_ERR_NONE) return false;
  if ((st = radio.setOutputPower(CFG.LORA_PWR_DBM))     != RADIOLIB_ERR_NONE) return false;
  return true;
}

// ---------------- RX-Hilfen ----------------

static void updateRxStats() {
  s_lastRssi = radio.getRSSI();
  s_lastSnr  = radio.getSNR();
}

// aus pl und ggf. pl["data"] rssi/snr ziehen (robust gg. verschiedene Watch-Builds)
static inline void extractRssiSnrFromPl(JsonVariantConst pl, volatile float& rssiOut, volatile float& snrOut) {
  float rssi = NAN, snr = NAN;
  if (pl["rssi"].is<float>()) rssi = pl["rssi"].as<float>();
  if (pl["snr"].is<float>())  snr  = pl["snr"].as<float>();
  if (isnan(rssi) && pl["data"]["rssi"].is<float>()) rssi = pl["data"]["rssi"].as<float>();
  if (isnan(snr)  && pl["data"]["snr"].is<float>())  snr  = pl["data"]["snr"].as<float>();
  rssiOut = rssi;
  snrOut  = snr;
}

// ---------------- RX-Task ----------------

static void loraTask(void* _) {
  for (;;) {
    String rx;
    int state = radio.receive(rx);
    if (state == RADIOLIB_ERR_NONE && rx.length() > 0) {
      s_rxCount++;
      updateRxStats();

      lastRx = rx;

      JsonDocument doc;
      if (!deserializeJson(doc, rx)) {
        const char* t     = doc["t"].is<const char*>()     ? doc["t"].as<const char*>()     : nullptr;
        const char* topic = doc["topic"].is<const char*>() ? doc["topic"].as<const char*>() : nullptr;

        if (t && topic && strcmp(t, "evt") == 0) {
          JsonVariantConst pl = doc["pl"];

          if (strcmp(topic, "ack") == 0) {
            if (pl["seq"].is<int>()) g_lastAckSeq = pl["seq"].as<int>();
            if (pl["ok"].is<bool>()) g_lastAckOk  = pl["ok"].as<bool>();
            g_lastAckAt = millis();
            extractRssiSnrFromPl(pl, g_lastAckRssi, g_lastAckSnr);

          } else if (strcmp(topic, "q/resp") == 0) {
            if (pl["id"].is<int>()) {
              g_lastRespId      = pl["id"].as<int>();
              g_lastRespPayload = rx;        // vollständiger Frame
              g_lastRespAt      = millis();
              extractRssiSnrFromPl(pl, g_lastRespRssi, g_lastRespSnr);
            }
          }
        }
      }

      displayStatus("RX ok");
    }

    // Kleine Pause, verhindert tight-loop, ohne RX zu vernachlässigen
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void startLoraTask() {
  TaskHandle_t handle = nullptr;
  xTaskCreatePinnedToCore(loraTask, "LoRaTask", 4096, nullptr, 1, &handle, 0);
}

// ---------------- TX/Recover API ----------------

int loraSafeTransmit(String& frame) {
  // IFG einhalten
  unsigned long now = millis();
  if (now - lastTxMs < IFG_MS) {
    delay((uint32_t)(IFG_MS - (now - lastTxMs)));
  }

  // Serialisieren: kein paralleler TX
  if (s_txMutex) xSemaphoreTake(s_txMutex, portMAX_DELAY);

  // definierter TX-Zyklus
  radio.standby();
  int state = radio.transmit(frame);
  lastTxMs  = millis();
  s_txCount++;
  s_lastTxErr = state;

  // immer wieder in RX zurückkehren
  radio.startReceive();

  if (s_txMutex) xSemaphoreGive(s_txMutex);
  return state;
}

void loraReset() {
  if (s_txMutex) xSemaphoreTake(s_txMutex, portMAX_DELAY);
  radio.standby();
  (void)loraApplyParams();
  radio.startReceive();
  if (s_txMutex) xSemaphoreGive(s_txMutex);
}

bool loraFlush() {
  if (s_txMutex) xSemaphoreTake(s_txMutex, portMAX_DELAY);
  radio.standby();
  int st = radio.startReceive();
  if (s_txMutex) xSemaphoreGive(s_txMutex);
  return (st == RADIOLIB_ERR_NONE);
}

// ---------------- Stats für HTTP ----------------

void loraGetStats(JsonDocument& out) {
  JsonObject s = out["stats"].to<JsonObject>();
  s["tx"]       = (uint32_t)s_txCount;
  s["rx"]       = (uint32_t)s_rxCount;
  s["last_tx"]  = (int)s_lastTxErr;
  if (!isnan(s_lastRssi)) s["rssi"] = s_lastRssi;
  if (!isnan(s_lastSnr))  s["snr"]  = s_lastSnr;
}
