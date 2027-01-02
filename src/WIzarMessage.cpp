#include "WIzarMessage.h"

#include <stdio.h>
#include <string.h>

static uint32_t littleEndian(const uint8_t *bytes)
{
  return bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static uint32_t bigEndian(const uint8_t *bytes)
{
  return (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 | bytes[3];
}

// "3 out of 6" code: each group of 4 bits is sent as 6 bits with 3 ones. size: decoded bytes.
// false when a group is not valid
bool WIzarMessage::decode3of6(const uint8_t *encoded, uint8_t size, uint8_t *decoded)
{
  static const uint8_t codes[16] = {0x16, 0x0D, 0x0E, 0x0B, 0x1C, 0x19, 0x1A, 0x13,
                                    0x2C, 0x25, 0x26, 0x23, 0x34, 0x31, 0x32, 0x29};

  for (uint16_t nibble = 0; nibble < size * 2; nibble++)
  {
    // the 6 bits start at an even position: 0, 2, 4 or 6 in their first byte
    const uint16_t position = nibble * 6;
    const uint8_t offset = position & 7;
    const uint8_t *from = encoded + position / 8;
    const uint8_t code = (offset <= 2 ? from[0] >> (2 - offset) : (from[0] << (offset - 2)) | (from[1] >> (10 - offset))) & 0x3F;

    uint8_t value = 0;
    while (value < 16 && codes[value] != code)
      value++;
    if (value == 16)
      return false;

    if (nibble & 1)
      decoded[nibble / 2] |= value;
    else
      decoded[nibble / 2] = value << 4;
  }
  return true;
}

// CRC of a block (polynomial 0x3D65), stored inverted after its bytes. size: without the CRC
bool WIzarMessage::checkCrc(const uint8_t *block, uint8_t size)
{
  uint16_t crc = 0;
  for (uint8_t i = 0; i < size; i++)
  {
    crc ^= (uint16_t)block[i] << 8;
    for (uint8_t bit = 0; bit < 8; bit++)
      crc = crc & 0x8000 ? (crc << 1) ^ 0x3D65 : crc << 1;
  }
  crc = ~crc;
  return block[size] == (crc >> 8) && block[size + 1] == (crc & 0xFF);
}

// Frame size, CRCs included: a first block of 10 bytes, then blocks of 16 bytes (the last one may be shorter)
uint8_t WIzarMessage::frameSize(uint8_t length)
{
  return 1 + length + 2 + (length - 9 + 15) / 16 * 2;
}

uint8_t WIzarMessage::encodedSize(const uint8_t *encoded)
{
  uint8_t header[HEADER_SIZE];
  if (!decode3of6(encoded, HEADER_SIZE, header) || header[0] < 10 || header[0] > MAX_LENGTH || !checkCrc(header, 10))
    return 0;
  return (frameSize(header[0]) * 3 + 1) / 2;
}

bool WIzarMessage::decode(const uint8_t *encoded, size_t size)
{
  if (size < HEADER_ENCODED_SIZE)
    return false;
  const uint8_t expectedSize = encodedSize(encoded);
  if (!expectedSize || size < expectedSize)
    return false;

  // decode, then check and remove the CRCs
  uint8_t frame[MAX_FRAME_SIZE];
  const uint8_t received = expectedSize * 2 / 3;
  if (!decode3of6(encoded, received, frame))
    return false;
  const uint8_t length = frame[0] + 1;
  uint8_t done = 10; // the header has just been checked
  for (uint8_t from = HEADER_SIZE; done < length;)
  {
    const uint8_t blockSize = length - done < 16 ? length - done : 16;
    if (!checkCrc(frame + from, blockSize))
      return false;
    memmove(frame + done, frame + from, blockSize);
    done += blockSize;
    from += blockSize + 2;
  }

  // 0: length, 1: control, 2: manufacturer, 4: id, 8: version, 9: type, 10: content type (0xA0 and up: defined by the
  // manufacturer), 11: battery and alarms, 15: encrypted content
  static const uint8_t CONTENT = 15;
  static const uint8_t CONTENT_SIZE = 5; // 0x4B, then the reading
  if (length < CONTENT + CONTENT_SIZE || (frame[10] & 0xF0) != 0xA0)
    return false;

  // the content is combined with a sequence of bits depending on the header and one of the two standard keys
  static const uint32_t keys[] = {0xDFD109E8, 0xB71F0AE8};
  uint8_t content[CONTENT_SIZE];
  bool decrypted = false;
  for (uint32_t key : keys)
  {
    key ^= bigEndian(frame + 2) ^ bigEndian(frame + 6) ^ bigEndian(frame + 10);
    for (uint8_t i = 0; i < CONTENT_SIZE; i++)
    {
      for (uint8_t bit = 0; bit < 8; bit++)
        key = key << 1 | (((key >> 1) ^ (key >> 2) ^ (key >> 11) ^ (key >> 31)) & 1);
      content[i] = frame[CONTENT + i] ^ (key & 0xFF);
    }
    decrypted = content[0] == 0x4B;
    if (decrypted)
      break;
  }
  if (!decrypted)
    return false;

  *this = WIzarMessage();
  id = littleEndian(frame + 4);
  usage = littleEndian(content + 1);

  battery = frame[12] & 0x1F;

  const struct
  {
    uint8_t byte, mask;
    uint16_t alarm;
  } bits[ALARM_COUNT] = {{11, 0x80, General}, {12, 0x80, Leak}, {12, 0x40, PreviousLeak}, {12, 0x20, Blocked},
                         {13, 0x80, Backflow}, {13, 0x40, Underflow}, {13, 0x20, Overflow}, {13, 0x10, Submarine},
                         {13, 0x08, SensorFraud}, {13, 0x02, MechanicalFraud}, {13, 0x01, PreviousMechanicalFraud}};
  for (const auto &bit : bits)
    if (frame[bit.byte] & bit.mask)
      alarms |= bit.alarm;

  // Sappel: the printed number is packed in the id, version and type
  if (frame[2] == 0x30 && frame[3] == 0x4C)
  {
    const uint32_t number = littleEndian(frame + 4) & 0x3FFFFFF; // year (2 digits) then 6 digits
    const uint8_t letters[3] = {(uint8_t)((frame[9] & 0x0F) << 1 | frame[8] >> 7), (uint8_t)((frame[8] & 0x7C) >> 2),
                                (uint8_t)((frame[8] & 0x03) << 3 | frame[7] >> 5)};
    if (number < 100000000)
      snprintf(serial, sizeof(serial), "%c%02u%c%c%06u", 64 + letters[0], (unsigned)(number / 1000000), 64 + letters[1],
               64 + letters[2], (unsigned)(number % 1000000));
  }
  return true;
}
