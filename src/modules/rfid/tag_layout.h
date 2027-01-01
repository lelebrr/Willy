#ifndef __TAG_LAYOUT_H__
#define __TAG_LAYOUT_H__

#include <stddef.h>
#include <stdint.h>
#include <string>

// Memory maps and NDEF decoding shared by every reader. No Arduino here on
// purpose: tools/test_tag_layout.cpp runs it on a computer.
namespace TagLayout {

// Sectors of a MIFARE Classic, 0 when the SAK is another kind of tag.
constexpr int classicSectors(uint8_t sak) {
  switch (sak) {
  case 0x09:
    return 5; // Mini
  case 0x08:
  case 0x88:
  case 0x28:
    return 16; // 1K
  case 0x19:
    return 32; // 2K
  case 0x18:
  case 0x38:
    return 40; // 4K
  default:
    return 0;
  }
}

constexpr int sectorSize(int sector) { return sector < 32 ? 4 : 16; }
constexpr int firstBlock(int sector) {
  return sector < 32 ? sector * 4 : 128 + (sector - 32) * 16;
}
constexpr int sectorOf(int block) {
  return block < 128 ? block / 4 : 32 + (block - 128) / 16;
}
constexpr bool isTrailer(int block) {
  return block < 128 ? block % 4 == 3 : block % 16 == 15;
}

// Whether reading this trailer with key A returns the real key B
constexpr bool keyBReadable(const uint8_t *trailer) {
  const int c1 = trailer[7] >> 7 & 1;
  const int c2 = trailer[8] >> 3 & 1;
  const int c3 = trailer[8] >> 7 & 1;
  return !c1 && !(c2 && c3);
}

// Whether a trailer can go to another tag: consistent access bits (wrong ones
// kill the sector for good) and both keys known. Unknown keys are dumped as
// zeros, so a real key A of zeros is refused too.
constexpr bool trailerComplete(const uint8_t *trailer) {
  const int c1 = trailer[7] >> 4, c2 = trailer[8] & 0x0F, c3 = trailer[8] >> 4;
  if ((trailer[6] & 0x0F) != (c1 ^ 0x0F) || trailer[6] >> 4 != (c2 ^ 0x0F) ||
      (trailer[7] & 0x0F) != (c3 ^ 0x0F))
    return false;
  bool keyA = false, keyB = false;
  for (int i = 0; i < 6; i++) {
    keyA = keyA || trailer[i];
    keyB = keyB || trailer[10 + i];
  }
  return keyA && (keyB || keyBReadable(trailer));
}

// First page after the user memory of an Ultralight/NTAG. What comes next is
// lock bits, configuration and password: writing there can lock the tag.
// `cc` is page 3, used when the page count is not one of the known chips.
constexpr int userEnd(int totalPages, const uint8_t *cc = nullptr) {
  switch (totalPages) {
  case 16: // Ultralight
  case 20: // Ultralight EV1 48 bytes, NTAG210
    return 16;
  case 41: // Ultralight EV1 128 bytes, NTAG212
    return 36;
  case 42: // NTAG203
  case 44: // Ultralight C, the key pages can not be read
  case 45: // NTAG213
    return 40;
  case 135: // NTAG215
    return 130;
  case 231: // NTAG216
    return 226;
  default: {
    const int end = cc && cc[0] == 0xE1 && cc[2] ? 4 + cc[2] * 2 : 16;
    return end < totalPages ? end : totalPages;
  }
  }
}

constexpr const char *ultralightName(int totalPages) {
  switch (totalPages) {
  case 16:
    return "MIFARE Ultralight";
  case 20:
    return "MIFARE Ultralight EV1 48B";
  case 41:
    return "MIFARE Ultralight EV1 128B";
  case 42:
    return "NTAG203";
  case 44:
    return "MIFARE Ultralight C";
  case 45:
    return "NTAG213";
  case 135:
    return "NTAG215";
  case 231:
    return "NTAG216";
  default:
    return nullptr;
  }
}

// Payload of the NDEF record that makes an Android phone join a network
// ("application/vnd.wfa.wsc"). No password means an open network.
inline std::string wifiCredential(const std::string &ssid,
                                  const std::string &password) {
  auto field = [](uint16_t id, const std::string &value) {
    return std::string{(char)(id >> 8), (char)id, (char)(value.size() >> 8),
                       (char)value.size()} +
           value;
  };
  const bool open = password.empty();
  return field(0x100E,
               field(0x1026, "\x01") + field(0x1045, ssid) +
                   field(0x1003, {0, (char)(open ? 0x01 : 0x20)}) + // WPA2
                   field(0x100F, {0, (char)(open ? 0x01 : 0x08)}) + // AES
                   field(0x1027, password) +
                   field(0x1020, std::string(6, (char)0xFF))); // any device
}

inline std::string uriPrefix(uint8_t code) {
  static const char *const prefixes[] = {
      "",           "http://www.", "https://www.", "http://",      "https://",
      "tel:",       "mailto:",     "ftp://anonymous:anonymous@",   "ftp://ftp.",
      "ftps://",    "sftp://",     "smb://",       "nfs://",       "ftp://",
      "dav://",     "news:",       "telnet://",    "imap:",        "rtsp://",
      "urn:",       "pop:",        "sip:",         "sips:",        "tftp:",
      "btspp://",   "btl2cap://",  "btgoep://",    "tcpobex://",   "irdaobex://",
      "file://",    "urn:epc:id:", "urn:epc:tag:", "urn:epc:pat:", "urn:epc:raw:",
      "urn:epc:",   "urn:nfc:"};
  return code < sizeof(prefixes) / sizeof(*prefixes) ? prefixes[code] : "";
}

// Readable text of the NDEF records in the user memory of a tag, one per line.
// Empty when there is no valid NDEF message.
inline std::string ndefText(const uint8_t *data, size_t size) {
  // Walks the TLVs up to the NDEF message (type 0x03)
  size_t at = 0;
  size_t end = 0;
  while (at < size) {
    const uint8_t type = data[at++];
    if (type == 0x00)
      continue;
    if (type == 0xFE || at >= size)
      return "";
    size_t length = data[at++];
    if (length == 0xFF) {
      if (at + 2 > size)
        return "";
      length = data[at] << 8 | data[at + 1];
      at += 2;
    }
    if (length > size - at)
      return "";
    if (type == 0x03) {
      end = at + length;
      break;
    }
    at += length;
  }

  std::string text;
  while (at + 3 <= end) {
    const uint8_t header = data[at++];
    const size_t typeLength = data[at++];
    size_t payloadLength = data[at++];
    if (!(header & 0x10)) { // long record, 4 byte length
      if (at + 3 > end)
        return "";
      payloadLength = payloadLength << 24 | data[at] << 16 | data[at + 1] << 8 |
                      data[at + 2];
      at += 3;
    }
    size_t idLength = 0;
    if (header & 0x08) {
      if (at >= end)
        return "";
      idLength = data[at++];
    }
    if (typeLength + idLength > end - at ||
        payloadLength > end - at - typeLength - idLength)
      return "";

    const std::string type((const char *)data + at, typeLength);
    const uint8_t *payload = data + at + typeLength + idLength;
    at += typeLength + idLength + payloadLength;

    std::string line;
    if ((header & 0x07) == 1 && type == "U" && payloadLength) {
      line = "URL: " + uriPrefix(payload[0]) +
             std::string((const char *)payload + 1, payloadLength - 1);
    } else if ((header & 0x07) == 1 && type == "T" && payloadLength &&
               (size_t)(payload[0] & 0x3F) + 1 <= payloadLength) {
      const size_t skip = (payload[0] & 0x3F) + 1;
      line = "Texto: " +
             std::string((const char *)payload + skip, payloadLength - skip);
    } else if (payloadLength || typeLength) {
      line = "Registro " + type + " (" + std::to_string(payloadLength) +
             " bytes)";
    }
    // The text comes from the tag: keep control bytes out of the screen
    for (char &c : line)
      if ((uint8_t)c < 0x20)
        c = ' ';
    if (!line.empty())
      text += line + "\n";
    if (header & 0x40) // message end
      break;
  }
  return text;
}

} // namespace TagLayout

#endif
