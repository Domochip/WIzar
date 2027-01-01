#ifndef WIzar_h
#define WIzar_h

#include "Main.h"
#include "base/SSEServer.h"
#include "base/Application.h"
#include "WIzarMeters.h"
#include "WIzarRadio.h"

class WIzar : public Application
{
private:
  // Followed meters, chosen in the Settings page: shown on the Overview
  static const uint8_t MAX_FOLLOWED = 4;
  struct FollowedMeter
  {
    uint32_t id;
    char name[32 * 3 + 1]; // 32 characters, UTF-8
  };
  FollowedMeter _followed[MAX_FOLLOWED];
  uint8_t _followedCount = 0;

  WIzarRadio _radio;
  WIzarMeters _meters;
  unsigned long _listeningMillis = 0;

  SSEServer _sse;

  int8_t followedIndex(uint32_t id) const;
  bool parseFollowedMeters(JsonVariant json);
  void fillMetersJSON(JsonVariant json);
  void broadcastStatus();

  void setConfigDefaultValues();
  bool parseConfigJSON(JsonVariant json, bool fromWebPage = false);
  void fillConfigJSON(JsonVariant json, bool forSaveFile = false);
  void fillStatusJSON(JsonVariant json);
  bool appInit(bool reInit = false);
  void appInitWebServer(WebServer &server);
  void appRun();

public:
  WIzar();
};

#endif
