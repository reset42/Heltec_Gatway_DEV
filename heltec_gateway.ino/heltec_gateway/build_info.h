// build_info.h
#pragma once

#ifndef APP_VERSION
  #define APP_VERSION "v1.0.0-dev"
#endif

#ifndef APP_NAME
  #define APP_NAME "heltec-gateway"
#endif

// Git-Hash kann (optional) per Buildflag reingereicht werden, z. B. -DGIT_HASH=\"abc1234\"
#ifndef GIT_HASH
  #define GIT_HASH "nogit"
#endif

// ISO-ähnlicher Build-String aus __DATE__/__TIME__
#define BUILD_DATE __DATE__
#define BUILD_TIME __TIME__

inline const char* build_iso8601()
{
  // __DATE__="Sep 30 2025"  __TIME__="14:37:01"
  // Für Debug reicht das als getrennte Felder; daher geben wir nur zurück, was wir haben.
  // (Vollständiges ISO8601 wäre Overkill ohne strptime.)
  return BUILD_DATE " " BUILD_TIME; 
}
