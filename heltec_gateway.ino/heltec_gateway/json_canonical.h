// json_canonical.h
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Print.h>

// Canonical JSON writer (implemented in app_utils.cpp)
void serializeCanonical(JsonVariantConst v, Print& out);

// Convenience: attach MAC field into a frame document if possible.
// Expects keys: "t", "topic", "pl".
void makeMacInto(JsonDocument& frame, const String& psk);
