#include "json_canonical.h"
#include "app_utils.h"   // serializeCanonical(), makeMac()

void makeMacInto(JsonDocument& frame, const String& psk) {
  if (!psk.length()) return;
  const char* t = frame["t"].is<const char*>() ? frame["t"].as<const char*>() : nullptr;
  const char* topic = frame["topic"].is<const char*>() ? frame["topic"].as<const char*>() : nullptr;
  JsonVariantConst pl = frame["pl"];
  if (!t || !topic || pl.isNull()) return;
  frame["mac"] = makeMac(psk, t, topic, pl);
}
