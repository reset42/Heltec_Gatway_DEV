// Public vars coming from app_lora.cpp
extern String lastRx;

extern volatile int32_t  g_lastAckSeq;
extern volatile bool     g_lastAckOk;
extern volatile uint32_t g_lastAckAt;

extern volatile int32_t  g_lastRespId;
extern String            g_lastRespPayload;
extern volatile uint32_t g_lastRespAt;

// NEU: Pegel zum letzten ACK/RESP
extern volatile float g_lastAckRssi;
extern volatile float g_lastAckSnr;
extern volatile float g_lastRespRssi;
extern volatile float g_lastRespSnr;

// LoRa control
bool loraBegin();
void startLoraTask();
int  loraSafeTransmit(String& frame);
void loraReset();

// Apply current CFG.* modem params to the radio
bool loraApplyParams();

// Flush RX/TX & re-arm receive (soft recover)
bool loraFlush();

// Lightweight stats (optional/approx.)
void loraGetStats(JsonDocument& out);
