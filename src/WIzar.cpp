#include "WIzar.h"

//------------------------------------------
// Index of a meter in the followed ones, -1 if it is not followed
int8_t WIzar::followedIndex(uint32_t id) const
{
  for (uint8_t i = 0; i < _followedCount; i++)
    if (_followed[i].id == id)
      return i;
  return -1;
}

//------------------------------------------
// Followed meters from an array [{"id":564165685,"name":"Water"}], false (nothing changed) when invalid
bool WIzar::parseFollowedMeters(JsonVariant json)
{
  if (!json.is<JsonArray>() || json.size() > MAX_FOLLOWED)
    return false;

  FollowedMeter meters[MAX_FOLLOWED];
  uint8_t count = 0;
  for (JsonVariant item : json.as<JsonArray>())
  {
    const uint32_t id = item[F("id")].as<uint32_t>();
    const char *name = item[F("name")].as<const char *>();
    if (!id || !name || !name[0])
      return false;
    for (uint8_t i = 0; i < count; i++)
      if (meters[i].id == id)
        return false;
    meters[count].id = id;
    strlcpy(meters[count].name, name, sizeof(meters[count].name));
    count++;
  }

  memcpy(_followed, meters, sizeof(meters));
  _followedCount = count;

  return true;
}

//------------------------------------------
// Meters for the Settings page: every meter heard, and the followed ones even when not heard (without reading)
void WIzar::fillMetersJSON(JsonVariant json)
{
  json[F("radio")] = _radio.detected();
  json[F("max")] = (uint8_t)MAX_FOLLOWED;
  json[F("listening")] = (millis() - _listeningMillis) / 1000;

  JsonArray list = json[F("meters")].to<JsonArray>();
  for (const WIzarMeters::Meter &meter : _meters)
  {
    if (!meter.id || !meter.count)
      continue;
    JsonObject item = list.add<JsonObject>();
    item[F("id")] = meter.id;
    item[F("usage")] = meter.usage;
    item[F("age")] = (millis() - meter.heardMillis) / 1000;
    item[F("count")] = meter.count;
    const int8_t index = followedIndex(meter.id);
    if (index >= 0)
      item[F("name")] = (const char *)_followed[index].name;
  }
  for (uint8_t i = 0; i < _followedCount; i++)
  {
    if (_meters.findHeard(_followed[i].id))
      continue;
    JsonObject item = list.add<JsonObject>();
    item[F("id")] = _followed[i].id;
    item[F("name")] = (const char *)_followed[i].name;
  }
}

//------------------------------------------
// Send the status to the Overview pages
void WIzar::broadcastStatus()
{
  JsonDocument json;
  fillStatusJSON(json);
  _sse.broadcast(json);
}

//------------------------------------------
// Used to initialize configuration properties to default values
void WIzar::setConfigDefaultValues()
{
  _followedCount = 0;
}

//------------------------------------------
// Parse JSON object into configuration properties
bool WIzar::parseConfigJSON(JsonVariant json, bool fromWebPage /* = false */)
{
  // followed meters: an array in the saved file, its JSON text from the web page (hidden field of the form)
  // checked first, nothing else is changed when they are invalid
  JsonVariant meters = json[F("meters")];
  if (meters.is<const char *>())
  {
    JsonDocument list;
    if (deserializeJson(list, meters.as<const char *>()) || !parseFollowedMeters(list.as<JsonVariant>()))
      return false;
  }
  else if (!meters.isNull() && !parseFollowedMeters(meters))
    return false;

  return true;
}

//------------------------------------------
// Generate JSON from configuration properties
void WIzar::fillConfigJSON(JsonVariant json, bool forSaveFile /* = false */)
{
  JsonDocument list;
  JsonArray meters = list.to<JsonArray>();
  for (uint8_t i = 0; i < _followedCount; i++)
  {
    JsonObject meter = meters.add<JsonObject>();
    meter[F("id")] = _followed[i].id;
    meter[F("name")] = (const char *)_followed[i].name;
  }
  if (forSaveFile)
    json[F("meters")] = list;
  else
  {
    String text;
    serializeJson(list, text);
    json[F("meters")] = text;
  }
}

//------------------------------------------
// Generate JSON of application status
void WIzar::fillStatusJSON(JsonVariant json)
{
  json[F("radio")] = _radio.detected();

  JsonArray meters = json[F("meters")].to<JsonArray>();
  for (uint8_t i = 0; i < _followedCount; i++)
  {
    JsonObject item = meters.add<JsonObject>();
    item[F("id")] = _followed[i].id;
    item[F("name")] = (const char *)_followed[i].name;
    if (const WIzarMeters::Meter *meter = _meters.findHeard(_followed[i].id))
    {
      item[F("usage")] = meter->usage;
      item[F("age")] = (millis() - meter->heardMillis) / 1000;
    }
  }
}

//------------------------------------------
// code to execute during initialization and reinitialization of the app
bool WIzar::appInit(bool reInit /* = false */)
{
  // the radio listens to every meter: nothing to change when the configuration does
  if (!reInit)
  {
    _listeningMillis = millis();
    _radio.init();
  }

  broadcastStatus();

  return _radio.detected();
}

//------------------------------------------
// code to register web request answer to the web server
void WIzar::appInitWebServer(WebServer &server)
{
  // meters heard, for the Settings page
  server.on(F("/gmeters"), HTTP_GET,
            [this, &server]()
            {
              SERVER_KEEPALIVE_FALSE()
              JsonDocument json;
              fillMetersJSON(json);
              String payload;
              serializeJson(json, payload);
              server.sendHeader(F("Cache-Control"), F("no-cache"));
              server.send(200, F("application/json"), payload);
            });

  _sse.init(getAppIdChar(), server);
}

//------------------------------------------
// Run for application
void WIzar::appRun()
{
  IzarResultData data;
  if (_radio.receive(data) &&
      _meters.add(data.meterId, data.waterUsage, millis(), [this](uint32_t id)
                  { return followedIndex(id) >= 0; }))
  {
    if (followedIndex(data.meterId) >= 0)
      broadcastStatus();
  }
  if (_radio.detectionChanged())
    broadcastStatus();

  _sse.loop();
}

//------------------------------------------
// Constructor
WIzar::WIzar() : Application(CustomApp)
{
}

//------------------------------------------
// Custom Application object, used by Main.cpp only through Application
static WIzar custom;
Application &customApp = custom;
