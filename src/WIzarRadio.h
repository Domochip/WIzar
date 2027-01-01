#ifndef WIzarRadio_h
#define WIzarRadio_h

#include <Arduino.h>
#include <izar_wmbus.h>

// CC1101 radio module, receiving Izar meters with the izar-wmbus-esp library.
// The library waits forever for a module that doesn't answer: its presence is checked before each use.
class WIzarRadio
{
private:
  // wiring set by the library (D5, D6, D7 and D8 on a D1 mini)
  static const uint8_t SCK_GPIO = 14;
  static const uint8_t MISO_GPIO = 12;
  static const uint8_t MOSI_GPIO = 13;
  static const uint8_t CS_GPIO = 15;

  // the reception buffer of the CC1101 (64 bytes) fills up in about 5 ms: read more often, messages would be cut
  static const uint32_t POLL_PERIOD = 300;
  static const uint32_t RETRY_PERIOD = 5000; // module missing

  IzarWmbus _izar;
  bool _detected = false;
  uint32_t _lastPollMillis = 0;

  static uint8_t transfer(uint8_t value);
  static bool probe();

public:
  void init();
  bool detected() const { return _detected; }
  // true when a message of an Izar meter was received (every meter around, whatever its id)
  bool receive(IzarResultData &data);
  // true once when the module was lost or found again since the last call
  bool detectionChanged();

private:
  bool _reported = false;
};

#endif
