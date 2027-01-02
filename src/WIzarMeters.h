#ifndef WIzarMeters_h
#define WIzarMeters_h

#include <stdint.h>
#include "WIzarMessage.h"

// Meters heard by the radio, with their last plausible reading.
// A reading counts only once it is consistent with another one of the same meter: packets of other wireless devices
// and corrupted ones give random values, so they are never listed nor published (a real meter shows at its 2nd message).
// No Arduino dependency: time is given by the caller (millis).
class WIzarMeters
{
public:
  static const uint8_t SIZE = 24;            // meters kept: the ones heard longest ago are replaced first
  static const uint32_t MAX_DIFFERENCE = 1000; // litres between two consistent readings

  struct Meter
  {
    uint32_t id = 0;          // 0: free slot
    uint32_t usage = 0;       // last plausible reading, in litres
    uint32_t heardMillis = 0; // when it was received
    uint16_t count = 0;       // messages heard, 0 until the reading is plausible

    WIzarMessage message; // last plausible one, set by the caller

    uint32_t lastUsage = 0;  // last reading received, plausible or not
    uint32_t lastMillis = 0; // when it was received
  };

private:
  Meter _meters[SIZE];

  static bool consistent(uint32_t a, uint32_t b) { return (a > b ? a - b : b - a) <= MAX_DIFFERENCE; }

  // slot for a new meter: a free one, else the one heard longest ago (never listed ones first), nullptr when all are kept
  template <typename Keep>
  Meter *newSlot(uint32_t now, Keep keep)
  {
    Meter *slot = nullptr;
    for (Meter &meter : _meters)
    {
      if (!meter.id)
        return &meter;
      if (keep(meter.id))
        continue;
      if (!slot || (!meter.count && slot->count) ||
          (!meter.count == !slot->count && now - meter.lastMillis > now - slot->lastMillis))
        slot = &meter;
    }
    return slot;
  }

public:
  // Reading received; keep(id): true for the meters never to be replaced (followed ones).
  // Returns true when the reading is plausible
  template <typename Keep>
  bool add(uint32_t id, uint32_t usage, uint32_t now, Keep keep)
  {
    if (!id)
      return false;

    Meter *meter = find(id);
    if (!meter)
    {
      meter = newSlot(now, keep);
      if (!meter)
        return false;
      *meter = Meter();
      meter->id = id;
      meter->lastUsage = usage;
      meter->lastMillis = now;
      return false;
    }

    // compared with the previous message too: a reading that really jumped (long silence) is accepted at its 2nd message
    const bool plausible = consistent(usage, meter->lastUsage) || (meter->count && consistent(usage, meter->usage));
    meter->lastUsage = usage;
    meter->lastMillis = now;
    if (!plausible)
      return false;

    meter->usage = usage;
    meter->heardMillis = now;
    if (!meter->count)
      meter->count = 1; // the first message counts too
    if (meter->count < UINT16_MAX)
      meter->count++;
    return true;
  }

  Meter *find(uint32_t id)
  {
    for (Meter &meter : _meters)
      if (meter.id == id)
        return &meter;
    return nullptr;
  }

  // meter with a plausible reading, nullptr otherwise
  const Meter *findHeard(uint32_t id)
  {
    const Meter *meter = id ? find(id) : nullptr;
    return meter && meter->count ? meter : nullptr;
  }

  const Meter *begin() const { return _meters; }
  const Meter *end() const { return _meters + SIZE; }
};

#endif
