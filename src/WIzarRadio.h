#ifndef WIzarRadio_h
#define WIzarRadio_h

#include <Arduino.h>
#include "WIzarMessage.h"

// CC1101 radio module, receiving the messages of Izar meters (868.95 MHz, wireless M-Bus mode T1).
// Driven by software on the SPI lines, which never waits for a module that doesn't answer.
// Only the SPI lines are needed: messages are found by asking the module how many bytes it has received.
class WIzarRadio
{
private:
  // D5, D6, D7 and D8 on a D1 mini
  static const uint8_t SCK_GPIO = 14;
  static const uint8_t MISO_GPIO = 12;
  static const uint8_t MOSI_GPIO = 13;
  static const uint8_t CS_GPIO = 15;

  static const uint32_t CHECK_PERIOD = 5000;    // module missing, or still configured
  static const uint32_t RESTART_PERIOD = 60000; // without any reception: calibrated again (temperature)
  static const uint32_t BYTE_MICROS = 80;       // 100 kbit/s

  bool _detected = false;
  bool _reported = false;
  uint32_t _lastCheckMillis = 0;
  uint32_t _lastStartMillis = 0;

  static bool select();
  static void unselect();
  static uint8_t transfer(uint8_t value);
  static uint8_t readRegister(uint8_t address);
  static uint8_t readStatus(uint8_t address);
  static void writeRegister(uint8_t address, uint8_t value);
  static void command(uint8_t value);
  static void readBytes(uint8_t *bytes, uint8_t count);
  static uint8_t receivedBytes();

  bool configure();
  void startReception();
  void lost();
  static bool readMessage(WIzarMessage &message);

public:
  void init();
  bool detected() const { return _detected; }
  // true when the message of an Izar meter was received (every meter around, whatever its id).
  // To call as often as possible: the module keeps 5 ms of reception only
  bool receive(WIzarMessage &message);
  // true once when the module was lost or found again since the last call
  bool detectionChanged();
};

#endif
