#ifndef WIzarMessage_h
#define WIzarMessage_h

#include <stddef.h>
#include <stdint.h>

// Message of an Izar meter (wireless M-Bus mode T1, frame format A, EN 13757-4), decoded from what the radio receives.
// No Arduino dependency.
class WIzarMessage
{
public:
  // bits of alarms
  enum Alarm : uint16_t
  {
    General = 1 << 0,
    Leak = 1 << 1,
    PreviousLeak = 1 << 2,
    Blocked = 1 << 3,
    Backflow = 1 << 4,
    Underflow = 1 << 5,
    Overflow = 1 << 6,
    Submarine = 1 << 7,
    SensorFraud = 1 << 8,
    MechanicalFraud = 1 << 9,
    PreviousMechanicalFraud = 1 << 10
  };
  static const uint8_t ALARM_COUNT = 11;
  static const uint16_t PAST_ALARMS = PreviousLeak | PreviousMechanicalFraud; // the meter remembers them
  static const uint16_t TAMPERING_ALARMS = SensorFraud | MechanicalFraud | PreviousMechanicalFraud;

  // sizes in bytes: a frame is made of blocks ending with a CRC, each byte is sent as 12 bits (3 out of 6 code)
  static const uint8_t MAX_LENGTH = 64; // length field: bytes after it, CRCs excluded
  static const uint8_t HEADER_SIZE = 12;
  static const uint8_t MAX_FRAME_SIZE = 1 + MAX_LENGTH + 2 + 4 * 2;
  static const uint8_t HEADER_ENCODED_SIZE = HEADER_SIZE * 3 / 2;
  static const uint8_t MAX_ENCODED_SIZE = (MAX_FRAME_SIZE * 3 + 1) / 2;

  uint32_t id = 0;
  uint32_t usage = 0; // litres
  uint16_t alarms = 0;
  uint8_t battery = 0;      // remaining life, in half years
  char serial[11 + 1] = ""; // number printed on the meter, known for the Sappel ones only
  int16_t signal = 0;       // strength in dBm, set by the radio (0: unknown)

  // Size of the encoded frame from its first bytes (HEADER_ENCODED_SIZE), 0 when they are not a valid header
  static uint8_t encodedSize(const uint8_t *encoded);

  // false when the frame is corrupted or doesn't come from an Izar meter
  bool decode(const uint8_t *encoded, size_t size);

private:
  static bool decode3of6(const uint8_t *encoded, uint8_t size, uint8_t *decoded);
  static bool checkCrc(const uint8_t *block, uint8_t size);
  static uint8_t frameSize(uint8_t length);
};

#endif
