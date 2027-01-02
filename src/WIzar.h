#ifndef WIzar_h
#define WIzar_h

#include "Main.h"
#include "base/MQTTMan.h"
#include "base/SSEServer.h"
#include "base/Application.h"
#include "WIzarMeters.h"
#include "WIzarRadio.h"

class WIzar : public Application
{
private:
  // MQTT types (same as WPalaControl), the category being the meter:
  //   Generic:            <baseTopic>/<meter id> = reading (litres)
  //   GenericJson:        <baseTopic>/<meter id> = {"Name":...,"Reading":...,"Alarms":...}
  //   GenericCategorized: <baseTopic>/<meter id>/Name, <baseTopic>/<meter id>/Reading, ...
  enum HaMqttType : uint8_t
  {
    Generic = 0,
    GenericJson = 1,
    GenericCategorized = 2
  };
  enum HaProtocol : uint8_t
  {
    Disabled = 0,
    Mqtt = 1
  };
  struct MQTT
  {
    HaMqttType type;
    uint32_t port;
    char username[64 + 1];
    char password[64 + 1];
    struct
    {
      char baseTopic[64 + 1];
    } generic;
    bool hassDiscoveryEnabled;
    char hassDiscoveryPrefix[32 + 1];
  };
  struct HomeAutomation
  {
    HaProtocol protocol;
    char hostname[64 + 1];
    uint16_t uploadPeriod; // seconds
    MQTT mqtt;
  };

  // Followed meters, chosen in the Settings page: shown on the Overview and published
  static const uint8_t MAX_FOLLOWED = 4;
  struct FollowedMeter
  {
    uint32_t id;
    char name[32 * 3 + 1]; // 32 characters, UTF-8
  };
  FollowedMeter _followed[MAX_FOLLOWED];
  uint8_t _followedCount = 0;
  bool _ignoreTampering = false; // tampering alarms neither shown nor published

  HomeAutomation _ha;

  WIzarRadio _radio;
  WIzarMeters _meters;
  unsigned long _listeningMillis = 0;

  MQTTMan _mqttMan;
  SSEServer _sse;
  MqttUpdate _mqttUpdate;
  MqttHassDiscovery _mqttHassDiscovery;
  bool _needPublish = false;
  unsigned long _lastPublishMillis = 0;
  uint8_t _readingsToPublish = 0; // bit n: _followed[n] has a reading not published yet

  // meters no longer followed: their Home Assistant device is removed at the next discovery publish
  uint32_t _removed[MAX_FOLLOWED];
  uint8_t _removedCount = 0;

  int8_t followedIndex(uint32_t id) const;
  bool parseFollowedMeters(JsonVariant json);
  String alarmNames(const WIzarMessage &message, bool past) const;
  void fillMessageJSON(JsonObject json, const WIzarMessage &message) const;
  void fillMetersJSON(JsonVariant json);
  void broadcastStatus();

  void mqttConnectedCallback();
  void mqttMessageCallback(char *topic, uint8_t *payload, unsigned int length);
  bool mqttPublishMeter(const FollowedMeter &followed, const WIzarMeters::Meter &meter);
  bool mqttPublishHassDiscovery();
  void publishTick();

  void setConfigDefaultValues();
  bool parseConfigJSON(JsonVariant json, bool fromWebPage = false);
  void validateConfig();
  void fillConfigJSON(JsonVariant json, bool forSaveFile = false);
  void fillStatusJSON(JsonVariant json);
  bool appInit(bool reInit = false);
  void appInitWebServer(WebServer &server);
  void appRun();

public:
  WIzar();
};

#endif
