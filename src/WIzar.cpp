#include "WIzar.h"

// Topics and Home Assistant ids use the meter id in hexadecimal: 21A07C35
static void meterIdToString(uint32_t id, char (&dest)[8 + 1])
{
  snprintf_P(dest, sizeof(dest), PSTR("%08lX"), (unsigned long)id);
}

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

  FollowedMeter previous[MAX_FOLLOWED];
  const uint8_t previousCount = _followedCount;
  memcpy(previous, _followed, sizeof(previous));
  memcpy(_followed, meters, sizeof(meters));
  _followedCount = count;

  // meters to remove from Home Assistant: the ones no longer followed, unless followed again meanwhile
  uint8_t removedCount = 0;
  for (uint8_t i = 0; i < _removedCount; i++)
    if (followedIndex(_removed[i]) < 0)
      _removed[removedCount++] = _removed[i];
  for (uint8_t i = 0; i < previousCount && removedCount < MAX_FOLLOWED; i++)
    if (followedIndex(previous[i].id) < 0)
      _removed[removedCount++] = previous[i].id;
  _removedCount = removedCount;

  return true;
}

//------------------------------------------
// Names of the current or past alarms of a meter, separated by commas, empty when there is none
String WIzar::alarmNames(const WIzarMessage &message, bool past) const
{
  uint16_t alarms = message.alarms & (past ? WIzarMessage::PAST_ALARMS : (uint16_t)~WIzarMessage::PAST_ALARMS);
  if (_ignoreTampering)
    alarms &= ~WIzarMessage::TAMPERING_ALARMS;

  // same order as the bits of WIzarMessage::Alarm
  static const char names[WIzarMessage::ALARM_COUNT][21] PROGMEM = {
      "General", "Leak", "Leak", "Blocked", "Backflow", "Underflow", "Overflow",
      "Submerged", "Sensor tampering", "Mechanical tampering", "Mechanical tampering"};

  String list;
  for (uint8_t i = 0; i < WIzarMessage::ALARM_COUNT; i++)
  {
    if (!(alarms & (1 << i)))
      continue;
    if (list.length())
      list += F(", ");
    list += FPSTR(names[i]);
  }
  return list;
}

//------------------------------------------
// What a meter sends besides its reading, for the web pages
void WIzar::fillMessageJSON(JsonObject json, const WIzarMessage &message) const
{
  if (message.serial[0])
    json[F("serial")] = (const char *)message.serial;
  json[F("battery")] = message.battery / 2.0f; // years
  json[F("alarms")] = alarmNames(message, false);
  json[F("pastalarms")] = alarmNames(message, true);
  if (message.signal)
    json[F("signal")] = message.signal; // dBm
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
    fillMessageJSON(item, meter.message);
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
// Subscribe to MQTT topics, then publish everything
void WIzar::mqttConnectedCallback()
{
  // subscribe to update/install topic
  _mqttUpdate.subscribe(_mqttMan);

  // subscribe to Home Assistant status topic and request discovery publish
  _mqttHassDiscovery.subscribe(_mqttMan, _ha.mqtt.hassDiscoveryEnabled, _ha.mqtt.hassDiscoveryPrefix);

  _readingsToPublish = 0xFF;
  _needPublish = true;

  broadcastStatus();
}

//------------------------------------------
// Callback used when an MQTT message arrived
void WIzar::mqttMessageCallback(char *topic, uint8_t *payload, unsigned int length)
{
  // Home Assistant restarted: republish discovery then states (not retained)
  if (_mqttHassDiscovery.handleMessage(topic, payload, length))
    return;

  // online firmware update requested on update/install
  _mqttUpdate.handleMessage(_mqttMan, topic, payload, length);
}

//------------------------------------------
// Publish the reading of a meter (litres) and what it sends with it, depending on the MQTT type
bool WIzar::mqttPublishMeter(const FollowedMeter &followed, const WIzarMeters::Meter &meter)
{
  char id[8 + 1];
  meterIdToString(followed.id, id);
  char reading[12];
  snprintf_P(reading, sizeof(reading), PSTR("%lu"), (unsigned long)meter.usage);

  char topic[MQTTMan::baseTopicSize + sizeof("/21A07C35/PastAlarms")]; // longest possible topic
  const int length = snprintf_P(topic, sizeof(topic), PSTR("%s/%s"), _mqttMan.getBaseTopic(), id);

  if (_ha.mqtt.type == HaMqttType::Generic)
    return _mqttMan.publish(topic, reading);

  JsonDocument json;
  json[F("Name")] = (const char *)followed.name;
  json[F("Reading")] = meter.usage;
  // not "None": Home Assistant reads it as an unknown value
  const String current = alarmNames(meter.message, false), past = alarmNames(meter.message, true);
  json[F("Alarms")] = current.length() ? current : String(F("No alarm"));
  json[F("PastAlarms")] = past.length() ? past : String(F("No alarm"));
  json[F("Battery")] = meter.message.battery / 2.0f; // years
  if (meter.message.serial[0])
    json[F("Serial")] = (const char *)meter.message.serial;
  if (meter.message.signal)
    json[F("Signal")] = meter.message.signal; // dBm

  if (_ha.mqtt.type == HaMqttType::GenericJson)
    return _mqttMan.publish(topic, json);

  // GenericCategorized: one topic per value
  bool res = true;
  for (JsonPairConst value : json.as<JsonObjectConst>())
  {
    snprintf_P(topic + length, sizeof(topic) - length, PSTR("/%s"), value.key().c_str());
    res = _mqttMan.publish(topic, value.value().as<String>().c_str()) && res;
  }
  return res;
}

//------------------------------------------
// Publish Home Assistant Discovery data to MQTT: the module, then one device per followed meter
bool WIzar::mqttPublishHassDiscovery()
{
  String uniqueIdPrefix;
  if (!mqttPublishHassMainDevice(_mqttMan, _ha.mqtt.hassDiscoveryPrefix, uniqueIdPrefix))
    return false;

  char id[8 + 1];

  // <type>.water_meter_<id><suffix>
  const auto entityId = [](const __FlashStringHelper *type, const char *id, const __FlashStringHelper *suffix)
  {
    String name(type);
    name += F(".water_meter_");
    name += id;
    if (suffix)
      name += suffix;
    name.toLowerCase();
    return name;
  };
  // where the value (key) of a meter is published, depending on the MQTT type
  const auto setState = [this](JsonDocument &json, const char *id, const __FlashStringHelper *key)
  {
    String topic(F("~/"));
    topic += id;
    if (_ha.mqtt.type == HaMqttType::GenericCategorized)
    {
      topic += '/';
      topic += key;
    }
    json[F("state_topic")] = topic;
    if (_ha.mqtt.type == HaMqttType::GenericJson)
    {
      String valueTemplate(F("{{ value_json."));
      valueTemplate += key;
      valueTemplate += F(" | default('') }}"); // Serial and Signal may be missing
      json[F("value_template")] = valueTemplate;
    }
  };

  // meters no longer followed: an empty discovery message removes their device
  while (_removedCount)
  {
    meterIdToString(_removed[_removedCount - 1], id);
    String topic(_ha.mqtt.hassDiscoveryPrefix);
    topic += F("/device/");
    topic += uniqueIdPrefix;
    topic += '_';
    topic += id;
    topic += F("/config");
    if (!_mqttMan.publish(topic.c_str(), "", true))
      return false;
    _removedCount--;
  }

  for (uint8_t i = 0; i < _followedCount; i++)
  {
    meterIdToString(_followed[i].id, id);
    String uniqueIdPrefixMeter = uniqueIdPrefix + '_' + id;

    // meter device (via the main device)
    String device;
    {
      JsonDocument json;
      json[F("identifiers")][0] = uniqueIdPrefixMeter;
      json[F("name")] = (const char *)_followed[i].name;
      json[F("model")] = F("Izar");
      json[F("serial_number")] = (const char *)id;
      json[F("via_device")] = uniqueIdPrefix;
      serializeJson(json, device);
    }

    if (!mqttPublishHassDevice(_mqttMan, _ha.mqtt.hassDiscoveryPrefix, uniqueIdPrefixMeter, device, nullptr,
                               [this, &id, &entityId, &setState](HassDevice &hassDevice)
                               {
                                 JsonDocument json;
                                 json[F("default_entity_id")] = entityId(F("sensor"), id, nullptr);
                                 json[F("device_class")] = F("water");
                                 json[F("name")] = nullptr; // named after the device
                                 json[F("state_class")] = F("total_increasing");
                                 json[F("unit_of_measurement")] = F("L");
                                 setState(json, id, F("Reading"));
                                 hassDevice.addEntity(json, F("sensor"), F("Reading"));

                                 // the Generic type has the reading only
                                 if (_ha.mqtt.type == HaMqttType::Generic)
                                   return;

                                 json.clear();
                                 json[F("default_entity_id")] = entityId(F("binary_sensor"), id, F("_leak"));
                                 json[F("device_class")] = F("problem");
                                 json[F("name")] = F("Leak");
                                 setState(json, id, F("Alarms"));
                                 json[F("value_template")] = _ha.mqtt.type == HaMqttType::GenericJson
                                                                 ? F("{{ iif('Leak' in value_json.Alarms, 'ON', 'OFF') }}")
                                                                 : F("{{ iif('Leak' in value, 'ON', 'OFF') }}");
                                 hassDevice.addEntity(json, F("binary_sensor"), F("Leak"));

                                 json.clear();
                                 json[F("default_entity_id")] = entityId(F("sensor"), id, F("_alarms"));
                                 json[F("icon")] = F("mdi:alert");
                                 json[F("name")] = F("Alarms");
                                 setState(json, id, F("Alarms"));
                                 hassDevice.addEntity(json, F("sensor"), F("Alarms"));

                                 json.clear();
                                 json[F("default_entity_id")] = entityId(F("sensor"), id, F("_past_alarms"));
                                 json[F("entity_category")] = F("diagnostic");
                                 json[F("icon")] = F("mdi:history");
                                 json[F("name")] = F("Past alarms");
                                 setState(json, id, F("PastAlarms"));
                                 hassDevice.addEntity(json, F("sensor"), F("PastAlarms"));

                                 json.clear();
                                 json[F("default_entity_id")] = entityId(F("sensor"), id, F("_battery_life"));
                                 json[F("entity_category")] = F("diagnostic");
                                 json[F("icon")] = F("mdi:battery-clock");
                                 json[F("name")] = F("Battery life");
                                 json[F("unit_of_measurement")] = F("years");
                                 setState(json, id, F("Battery"));
                                 hassDevice.addEntity(json, F("sensor"), F("Battery"));

                                 json.clear();
                                 json[F("default_entity_id")] = entityId(F("sensor"), id, F("_serial_number"));
                                 json[F("entity_category")] = F("diagnostic");
                                 json[F("icon")] = F("mdi:identifier");
                                 json[F("name")] = F("Serial number");
                                 setState(json, id, F("Serial"));
                                 hassDevice.addEntity(json, F("sensor"), F("Serial"));

                                 json.clear();
                                 json[F("default_entity_id")] = entityId(F("sensor"), id, F("_signal"));
                                 json[F("device_class")] = F("signal_strength");
                                 json[F("entity_category")] = F("diagnostic");
                                 json[F("name")] = F("Signal");
                                 json[F("state_class")] = F("measurement");
                                 json[F("unit_of_measurement")] = F("dBm");
                                 setState(json, id, F("Signal"));
                                 hassDevice.addEntity(json, F("sensor"), F("Signal"));
                               }))
      return false;
  }

  return true;
}

//------------------------------------------
// Publish the module status, and the readings received since the last publish
void WIzar::publishTick()
{
  if (!_mqttMan.connected())
    return;

  mqttPublishAllStatus(_mqttMan);

  for (uint8_t i = 0; i < _followedCount; i++)
  {
    if (!(_readingsToPublish & (1 << i)))
      continue;
    const WIzarMeters::Meter *meter = _meters.findHeard(_followed[i].id);
    // not published: kept for the next time
    if (meter && mqttPublishMeter(_followed[i], *meter))
      _readingsToPublish &= ~(1 << i);
  }
}

//------------------------------------------
// Used to initialize configuration properties to default values
void WIzar::setConfigDefaultValues()
{
  _followedCount = 0;
  _ignoreTampering = false;

  _ha.protocol = HaProtocol::Disabled;
  _ha.hostname[0] = 0;
  _ha.uploadPeriod = 60;

  _ha.mqtt.type = HaMqttType::GenericJson;
  _ha.mqtt.port = 1883;
  _ha.mqtt.username[0] = 0;
  _ha.mqtt.password[0] = 0;
  strcpy_P(_ha.mqtt.generic.baseTopic, PSTR("$model$"));
  _ha.mqtt.hassDiscoveryEnabled = true;
  strcpy_P(_ha.mqtt.hassDiscoveryPrefix, PSTR("homeassistant"));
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

  parseField(json[F("ignoretampering")], _ignoreTampering);

  parseField(json[F("haproto")], _ha.protocol);
  parseField(json[F("hahost")], _ha.hostname);
  parseField(json[F("haupperiod")], _ha.uploadPeriod);

  parseField(json[F("hamtype")], _ha.mqtt.type);
  parseField(json[F("hamport")], _ha.mqtt.port);
  parseField(json[F("hamu")], _ha.mqtt.username);
  parseSecret(json[F("hamp")], _ha.mqtt.password, fromWebPage);
  parseField(json[F("hamgbt")], _ha.mqtt.generic.baseTopic);
  parseField(json[F("hamhassde")], _ha.mqtt.hassDiscoveryEnabled);
  parseField(json[F("hamhassdp")], _ha.mqtt.hassDiscoveryPrefix);

  return true;
}

//------------------------------------------
// Fix the values which can't be used
void WIzar::validateConfig()
{
  if (_ha.uploadPeriod < 15)
    _ha.uploadPeriod = 15;
  if (!_ha.mqtt.port || _ha.mqtt.port > 65535)
    _ha.mqtt.port = 1883;
  if (!_ha.mqtt.hassDiscoveryPrefix[0])
    strcpy_P(_ha.mqtt.hassDiscoveryPrefix, PSTR("homeassistant"));
  if (_ha.mqtt.type > HaMqttType::GenericCategorized)
    _ha.mqtt.type = HaMqttType::GenericJson;

  // MQTT can't be used without broker or base topic
  if (_ha.protocol > HaProtocol::Mqtt || !_ha.hostname[0] || !_ha.mqtt.generic.baseTopic[0])
    _ha.protocol = HaProtocol::Disabled;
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

  json[F("ignoretampering")] = _ignoreTampering;
  json[F("haproto")] = _ha.protocol;
  json[F("hahost")] = _ha.hostname;
  json[F("haupperiod")] = _ha.uploadPeriod;

  json[F("hamtype")] = _ha.mqtt.type;
  json[F("hamport")] = _ha.mqtt.port;
  json[F("hamu")] = _ha.mqtt.username;
  // no placeholder when there is no password: the field stays empty
  if (_ha.mqtt.password[0])
    fillSecret(json, F("hamp"), _ha.mqtt.password, forSaveFile);
  json[F("hamgbt")] = _ha.mqtt.generic.baseTopic;
  json[F("hamhassde")] = _ha.mqtt.hassDiscoveryEnabled;
  json[F("hamhassdp")] = _ha.mqtt.hassDiscoveryPrefix;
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
      fillMessageJSON(item, meter->message);
    }
  }

  if (_mqttMan.enabled())
  {
    json[F("mqttstatus")] = _mqttMan.getStateString();
    _mqttMan.fillStatusJSON(json);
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

  // (re)start MQTT (only stopped if MQTT is not used)
  _mqttMan.begin(_ha.protocol == HaProtocol::Mqtt,
                 _ha.hostname, _ha.mqtt.port, _ha.mqtt.username, _ha.mqtt.password, _ha.mqtt.generic.baseTopic,
                 [this](bool) // first connection: nothing specific
                 { mqttConnectedCallback(); },
                 [this](char *topic, uint8_t *payload, unsigned int length)
                 { mqttMessageCallback(topic, payload, length); },
                 [this]()
                 { broadcastStatus(); });

  // readings are published as soon as possible, then the upload period restarts
  _readingsToPublish = 0xFF;
  _needPublish = true;
  _lastPublishMillis = millis();

  // publish update information (init and reinit) and restart the daily period
  _mqttUpdate.request();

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
  if (_mqttMan.enabled())
  {
    _mqttMan.loop();

    // publish Home Assistant discovery data when requested, then the states
    if (_mqttHassDiscovery.needPublish() && mqttPublishHassDiscovery())
    {
      _mqttHassDiscovery.published();
      _readingsToPublish = 0xFF;
      _needPublish = true;
    }

    // publish update information when requested and once a day
    _mqttUpdate.run(_mqttMan);
  }

  WIzarMessage message;
  if (_radio.receive(message) &&
      _meters.add(message.id, message.usage, millis(), [this](uint32_t id)
                  { return followedIndex(id) >= 0; }))
  {
    WIzarMessage &last = _meters.find(message.id)->message;
    if (!message.signal)
      message.signal = last.signal; // not measured this time
    last = message;
    const int8_t index = followedIndex(message.id);
    if (index >= 0)
    {
      _readingsToPublish |= 1 << index;
      broadcastStatus();
    }
  }
  if (_radio.detectionChanged())
    broadcastStatus();

  // request a publish every uploadPeriod seconds
  if (millis() - _lastPublishMillis >= _ha.uploadPeriod * 1000UL)
  {
    _lastPublishMillis += _ha.uploadPeriod * 1000UL;
    _needPublish = true;
  }

  if (_needPublish)
  {
    _needPublish = false;
    publishTick();
  }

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
