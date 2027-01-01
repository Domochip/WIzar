#include "WIzarRadio.h"
#include "Main.h"

// Decrypted message of the library (izar_wmbus.cpp): its first byte tells an Izar message from the one of another device,
// which fetchPacket returns as well
extern uint8_t decrypted[64];
static const uint8_t IZAR_MESSAGE = 0x4B;

// One byte on the SPI lines (mode 0), driven by software: nothing to wait for
uint8_t WIzarRadio::transfer(uint8_t value)
{
  uint8_t received = 0;
  for (uint8_t mask = 0x80; mask; mask >>= 1)
  {
    digitalWrite(MOSI_GPIO, (value & mask) ? HIGH : LOW);
    delayMicroseconds(1);
    digitalWrite(SCK_GPIO, HIGH);
    delayMicroseconds(1);
    if (digitalRead(MISO_GPIO))
      received |= mask;
    digitalWrite(SCK_GPIO, LOW);
  }
  return received;
}

// Reads the version register of the CC1101, giving up after a few milliseconds
bool WIzarRadio::probe()
{
  pinMode(CS_GPIO, OUTPUT);
  digitalWrite(CS_GPIO, HIGH);
  pinMode(SCK_GPIO, OUTPUT);
  digitalWrite(SCK_GPIO, LOW);
  pinMode(MOSI_GPIO, OUTPUT);
  pinMode(MISO_GPIO, INPUT_PULLUP); // nothing connected: reads high

  // the module pulls MISO low once selected and ready
  digitalWrite(CS_GPIO, LOW);
  delayMicroseconds(5);
  const uint32_t start = millis();
  while (digitalRead(MISO_GPIO) && millis() - start < 5)
    delayMicroseconds(50);

  uint8_t version = 0;
  if (!digitalRead(MISO_GPIO))
  {
    transfer(0x31 | 0xC0); // VERSION, status register read
    version = transfer(0);
  }
  digitalWrite(CS_GPIO, HIGH);

  return version != 0 && version != 0xFF;
}

void WIzarRadio::init()
{
  _lastPollMillis = millis();
  _detected = probe();
  if (_detected)
    _izar.init(0); // 0: every meter
  else
    LOG_SERIAL_PRINTLN(F("CC1101 radio module not detected"));
}

bool WIzarRadio::receive(IzarResultData &data)
{
  if (millis() - _lastPollMillis < (_detected ? POLL_PERIOD : RETRY_PERIOD))
    return false;

  // module found again: configured from scratch
  if (!_detected)
  {
    init();
    return false;
  }

  _lastPollMillis = millis();
  _detected = probe();
  if (!_detected)
  {
    LOG_SERIAL_PRINTLN(F("CC1101 radio module lost"));
    return false;
  }

  decrypted[0] = 0; // not written by the library when the message is too short
  const FetchResult result = _izar.fetchPacket(&data);
  if (result == FETCH_NO_DATA)
    _izar.ensureRx();
  return result == FETCH_SUCCESSFUL && decrypted[0] == IZAR_MESSAGE;
}

bool WIzarRadio::detectionChanged()
{
  const bool changed = _reported != _detected;
  _reported = _detected;
  return changed;
}
