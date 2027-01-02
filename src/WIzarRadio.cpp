#include "WIzarRadio.h"
#include "Main.h"

// CC1101 registers and commands used
static const uint8_t REG_SYNC1 = 0x04;
static const uint8_t REG_FIFO = 0x3F;
static const uint8_t STATUS_VERSION = 0x31;
static const uint8_t STATUS_RSSI = 0x34;
static const uint8_t STATUS_RXBYTES = 0x3B;
static const uint8_t COMMAND_RESET = 0x30;
static const uint8_t COMMAND_RECEIVE = 0x34;
static const uint8_t COMMAND_IDLE = 0x36;
static const uint8_t COMMAND_FLUSH = 0x3A;
static const uint8_t ACCESS_READ = 0x80;
static const uint8_t ACCESS_BURST = 0x40; // on a status register: tells it from a command

static const uint8_t FIFO_SIZE = 64;
static const uint8_t FIFO_OVERFLOW = 0x80; // in RXBYTES

// Registers differing from their reset value. Radio settings: Texas Instruments SWRA234 (wireless M-Bus, mode T, receiver)
static const uint8_t settings[][2] PROGMEM = {
    {0x00, 0x2E},                             // IOCFG2: pin not used
    {0x02, 0x2E},                             // IOCFG0: pin not used (reset value: a clock, which may disturb the radio)
    {REG_SYNC1, 0x54}, {0x05, 0x3D},          // start of a message
    {0x07, 0x00},                             // PKTCTRL1: nothing added to the message
    {0x08, 0x02},                             // PKTCTRL0: unlimited length, stopped by software
    {0x0B, 0x08},                             // FSCTRL1: intermediate frequency 203 kHz
    {0x0D, 0x21}, {0x0E, 0x6B}, {0x0F, 0xD0}, // FREQ: 868.95 MHz
    {0x10, 0x5C}, {0x11, 0x04},               // MDMCFG4, MDMCFG3: filter 325 kHz, 103 kbit/s
    {0x12, 0x05},                             // MDMCFG2: 2-FSK, 15 of the 16 start bits and a signal
    {0x15, 0x44},                             // DEVIATN: 38 kHz
    {0x17, 0x00},                             // MCSM1
    {0x18, 0x18},                             // MCSM0: calibrated each time the reception starts
    {0x19, 0x2E}, {0x1A, 0xBF},               // FOCCFG, BSCFG: frequency and bit rate followed
    {0x1B, 0x43}, {0x1C, 0x09}, {0x1D, 0xB5}, // AGCCTRL
    {0x21, 0xB6},                             // FREND1
    {0x23, 0xEA}, {0x24, 0x2A}, {0x25, 0x00}, {0x26, 0x1F}, // FSCAL
    {0x2C, 0x81}, {0x2D, 0x35}, {0x2E, 0x09}, // TEST
};

// Selects the module, which pulls MISO low when it is ready; false when it doesn't answer
bool WIzarRadio::select()
{
  digitalWrite(CS_GPIO, LOW);
  for (uint8_t i = 0; i < 100; i++)
  {
    delayMicroseconds(1);
    if (!digitalRead(MISO_GPIO))
      return true;
    if (i > 10)
      delayMicroseconds(20);
  }
  return false;
}

void WIzarRadio::unselect()
{
  digitalWrite(CS_GPIO, HIGH);
}

// One byte on the SPI lines (mode 0)
uint8_t WIzarRadio::transfer(uint8_t value)
{
  uint8_t received = 0;
  for (uint8_t mask = 0x80; mask; mask >>= 1)
  {
    digitalWrite(MOSI_GPIO, (value & mask) ? HIGH : LOW);
    digitalWrite(SCK_GPIO, HIGH);
    delayMicroseconds(1);
    if (digitalRead(MISO_GPIO))
      received |= mask;
    digitalWrite(SCK_GPIO, LOW);
  }
  return received;
}

// 0xFF when the module doesn't answer (not a value of the registers read here)
uint8_t WIzarRadio::readRegister(uint8_t address)
{
  uint8_t value = 0xFF;
  if (select())
  {
    transfer(address | ACCESS_READ);
    value = transfer(0);
  }
  unselect();
  return value;
}

uint8_t WIzarRadio::readStatus(uint8_t address)
{
  return readRegister(address | ACCESS_BURST);
}

void WIzarRadio::writeRegister(uint8_t address, uint8_t value)
{
  if (select())
  {
    transfer(address);
    transfer(value);
  }
  unselect();
}

void WIzarRadio::command(uint8_t value)
{
  if (select())
    transfer(value);
  unselect();
}

void WIzarRadio::readBytes(uint8_t *bytes, uint8_t count)
{
  if (select())
  {
    transfer(REG_FIFO | ACCESS_READ | ACCESS_BURST);
    while (count--)
      *bytes++ = transfer(0);
  }
  unselect();
}

// Bytes waiting in the module, with the FIFO_OVERFLOW bit. Read until stable: the value may change while it is sent
// (CC1101 errata). 0xFF when the module doesn't answer
uint8_t WIzarRadio::receivedBytes()
{
  uint8_t value = readStatus(STATUS_RXBYTES);
  for (uint8_t i = 0; i < 4; i++)
  {
    const uint8_t previous = value;
    value = readStatus(STATUS_RXBYTES);
    if (value == previous)
      break;
  }
  return value;
}

// Resets and configures the module, false when it doesn't answer
bool WIzarRadio::configure()
{
  pinMode(CS_GPIO, OUTPUT);
  unselect();
  pinMode(SCK_GPIO, OUTPUT);
  digitalWrite(SCK_GPIO, LOW);
  pinMode(MOSI_GPIO, OUTPUT);
  pinMode(MISO_GPIO, INPUT_PULLUP); // nothing connected: reads high

  delayMicroseconds(50);
  command(COMMAND_RESET);
  delay(1);

  const uint8_t version = readStatus(STATUS_VERSION);
  if (version == 0 || version == 0xFF)
    return false;

  for (const auto &setting : settings)
    writeRegister(pgm_read_byte(&setting[0]), pgm_read_byte(&setting[1]));
  return readRegister(REG_SYNC1) == 0x54;
}

// Forgets what was received and waits for the start of the next message
void WIzarRadio::startReception()
{
  command(COMMAND_IDLE);
  command(COMMAND_FLUSH);
  command(COMMAND_RECEIVE);
  _lastStartMillis = millis();
}

void WIzarRadio::init()
{
  _lastCheckMillis = millis();
  _detected = configure();
  if (_detected)
    startReception();
  else
    LOG_SERIAL_PRINTLN(F("CC1101 radio module not detected"));
}

void WIzarRadio::lost()
{
  _detected = false;
  _lastCheckMillis = millis();
  LOG_SERIAL_PRINTLN(F("CC1101 radio module lost"));
}

// Reads the message being received until its end: 9 ms at most, as nothing else can read it in time
bool WIzarRadio::readMessage(WIzarMessage &message)
{
  uint8_t encoded[WIzarMessage::MAX_ENCODED_SIZE];
  uint8_t size = 0;
  uint8_t expected = WIzarMessage::HEADER_ENCODED_SIZE;
  bool headerRead = false;
  int16_t signal = 0;
  const uint32_t start = micros();

  while (true)
  {
    const uint8_t waiting = receivedBytes();
    if (waiting == 0xFF)
      return false;

    // full: the module stopped receiving, but the messages of most meters fit in these bytes
    const bool full = waiting & FIFO_OVERFLOW;
    uint8_t count = full ? FIFO_SIZE : waiting;
    // the last byte must not be read while another one is being received (CC1101 errata)
    if (!full && count)
      count--;
    if (count > sizeof(encoded) - size)
      count = sizeof(encoded) - size;
    if (count)
    {
      readBytes(encoded + size, count);
      size += count;
    }

    if (!headerRead && size >= expected)
    {
      // measured while the message is being received
      if (!full)
        signal = (int8_t)readStatus(STATUS_RSSI) / 2 - 74;
      expected = WIzarMessage::encodedSize(encoded);
      if (!expected)
        return false; // noise, or a message in another format
      headerRead = true;
    }
    if (size >= expected)
      break;
    if (full || micros() - start > (expected + 10) * BYTE_MICROS)
      return false;
    delayMicroseconds(BYTE_MICROS);
  }

  if (!message.decode(encoded, size))
    return false;
  message.signal = signal;
  return true;
}

bool WIzarRadio::receive(WIzarMessage &message)
{
  const uint32_t now = millis();

  if (!_detected)
  {
    if (now - _lastCheckMillis >= CHECK_PERIOD)
      init();
    return false;
  }

  // the module may have restarted alone (power cut), and lost its settings
  if (now - _lastCheckMillis >= CHECK_PERIOD)
  {
    _lastCheckMillis = now;
    if (readRegister(REG_SYNC1) != 0x54)
    {
      _detected = configure();
      if (!_detected)
      {
        lost();
        return false;
      }
      startReception();
    }
  }

  const uint8_t waiting = receivedBytes();
  if (waiting == 0xFF)
  {
    lost();
    return false;
  }
  if (!waiting)
  {
    if (now - _lastStartMillis >= RESTART_PERIOD)
      startReception();
    return false;
  }

  const bool received = readMessage(message);
  startReception();
  return received;
}

bool WIzarRadio::detectionChanged()
{
  const bool changed = _reported != _detected;
  _reported = _detected;
  return changed;
}
