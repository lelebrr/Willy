/**
 * @file ir_codec.h
 * @brief Conversao entre os campos do arquivo .ir (Flipper) e os quadros da IRremoteESP8266.
 *
 * Nao toca no hardware, para poder ser testado no computador: tools/test_ir_codec.cpp
 */
#ifndef __IR_CODEC_H__
#define __IR_CODEC_H__

#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>
#include <algorithm>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <utility>
#include <vector>

// One signal of a .ir file, fields as written there
struct IRCode {
  IRCode(String protocol = "", String address = "", String command = "", String data = "",
         uint16_t bits = 32)
      : protocol(protocol), address(address), command(command), data(data), bits(bits) {}

  String protocol;
  String address;
  String command;
  String data; // raw timings, value or A/C state
  uint16_t bits = 32;
  String name = "";
  String type = "";
  uint16_t frequency = 0;
  String filepath = "";
};

struct IRFrame {
  decode_type_t type = decode_type_t::UNKNOWN;
  uint64_t data = 0; // MSB first, as the library sends it
  uint16_t bits = 0;
  bool rca = false; // the library has no RCA
};

inline int irHexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  c |= 0x20;
  return (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
}

// "07 01 00 00" or "07010000" -> bytes, in the order written
inline std::vector<uint8_t> irHexBytes(const char *text) {
  std::vector<uint8_t> bytes;
  while (*text) {
    int hi = irHexDigit(text[0]);
    int lo = hi < 0 ? -1 : irHexDigit(text[1]);
    if (lo < 0) {
      text++;
      continue;
    }
    bytes.push_back(hi << 4 | lo);
    text += 2;
  }
  return bytes;
}

// The address and command fields are 32-bit little endian
inline uint32_t irFieldValue(const char *text) {
  uint32_t value = 0;
  std::vector<uint8_t> bytes = irHexBytes(text);
  for (size_t i = 0; i < bytes.size() && i < 4; i++) value |= (uint32_t)bytes[i] << (8 * i);
  return value;
}

inline String irFieldText(uint32_t value) {
  char text[12];
  snprintf(text, sizeof(text), "%02X %02X %02X %02X", (unsigned)(value & 0xFF),
           (unsigned)(value >> 8 & 0xFF), (unsigned)(value >> 16 & 0xFF), (unsigned)(value >> 24));
  return String(text);
}

inline std::vector<uint16_t> irRawValues(const char *text) {
  std::vector<uint16_t> values;
  size_t count = 1;
  for (const char *p = text; *p; p++) count += *p == ' ';
  values.reserve(count);
  while (*text) {
    char *end;
    long us = labs(strtol(text, &end, 10));
    if (end == text) {
      text++;
      continue;
    }
    values.push_back(us > UINT16_MAX ? UINT16_MAX : us);
    text = end;
  }
  return values;
}

// Protocol, address and command as the Flipper names them -> frame. False: not a Flipper protocol
inline bool irEncodeFlipper(const char *protocol, uint32_t addr, uint32_t cmd, IRFrame &f) {
  auto is = [protocol](const char *name) { return strcasecmp(protocol, name) == 0; };
  auto lsbFirst = [&f](decode_type_t type, uint64_t data, uint16_t bits) {
    f.type = type;
    f.data = reverseBits(data, bits);
    f.bits = bits;
    return true;
  };
  f = IRFrame();

  if (is("NEC")) {
    addr &= 0xFF, cmd &= 0xFF;
    return lsbFirst(NEC, addr | (addr ^ 0xFF) << 8 | cmd << 16 | (cmd ^ 0xFF) << 24, 32);
  }
  if (is("NECext")) return lsbFirst(NEC, (addr & 0xFFFF) | cmd << 16, 32);
  if (is("NEC42")) {
    uint64_t a = addr & 0x1FFF, c = cmd & 0xFF;
    return lsbFirst(NEC, a | (a ^ 0x1FFF) << 13 | c << 26 | (c ^ 0xFF) << 34, 42);
  }
  if (is("NEC42ext"))
    return lsbFirst(NEC, (uint64_t)(addr & 0x3FFFFFF) | (uint64_t)(cmd & 0xFFFF) << 26, 42);
  if (is("Samsung32")) {
    addr &= 0xFF, cmd &= 0xFF;
    return lsbFirst(SAMSUNG, addr | addr << 8 | cmd << 16 | (cmd ^ 0xFF) << 24, 32);
  }
  if (is("Pioneer")) {
    addr &= 0xFF, cmd &= 0xFF;
    uint64_t half = reverseBits(addr | (addr ^ 0xFF) << 8 | cmd << 16 | (cmd ^ 0xFF) << 24, 32);
    f.type = PIONEER;
    f.data = half << 32 | half;
    f.bits = 64;
    return true;
  }
  if (is("SIRC")) return lsbFirst(SONY, (cmd & 0x7F) | (addr & 0x1F) << 7, 12);
  if (is("SIRC15")) return lsbFirst(SONY, (cmd & 0x7F) | (addr & 0xFF) << 7, 15);
  if (is("SIRC20")) return lsbFirst(SONY, (cmd & 0x7F) | (addr & 0x1FFF) << 7, 20);
  if (is("RC5") || is("RC5X")) {
    // The 13th bit is the 7th command bit, which RC5X sends inverted as the second start bit
    f.type = RC5;
    f.data = (cmd >> 6 & 1) << 12 | (addr & 0x1F) << 6 | (cmd & 0x3F);
    f.bits = 13;
    return true;
  }
  if (is("RC6")) {
    f.type = RC6;
    f.data = (addr & 0xFF) << 8 | (cmd & 0xFF);
    f.bits = 20;
    return true;
  }
  if (is("Kaseikyo")) {
    uint16_t vendor = addr >> 8;
    uint8_t parity = (vendor & 0xFF) ^ (vendor >> 8);
    uint8_t b2 = (addr & 0xF0) | ((parity & 0x0F) ^ (parity >> 4));
    uint8_t b3 = (cmd & 0x0F) << 4 | (addr & 0x0F);
    uint8_t b4 = (addr >> 24 & 0x03) << 6 | (cmd >> 4 & 0x3F);
    return lsbFirst(PANASONIC,
                    vendor | (uint64_t)b2 << 16 | (uint64_t)b3 << 24 | (uint64_t)b4 << 32 |
                        (uint64_t)(b2 ^ b3 ^ b4) << 40,
                    48);
  }
  if (is("RCA")) {
    f.rca = true;
    addr &= 0x0F, cmd &= 0xFF;
    return lsbFirst(decode_type_t::UNKNOWN,
                    addr | cmd << 4 | (addr ^ 0x0F) << 12 | (cmd ^ 0xFF) << 16, 24);
  }
  return false;
}

// Sends the frame once (with the minimum repeats its protocol asks for)
inline bool irTransmit(IRsend &tx, const IRFrame &f) {
  if (f.rca) {
    tx.sendGeneric(4000, 4000, 500, 2000, 500, 1000, 500, 8000, f.data, f.bits, 38, true, 0, 33);
    return true;
  }
  return tx.send(f.type, f.data, f.bits);
}

// Received signal -> Flipper fields. False when those fields would not rebuild the same signal
inline bool irDecodeFlipper(const decode_results &r, IRCode &code) {
  uint64_t lsb = reverseBits(r.value, r.bits);
  const char *name = nullptr;
  uint32_t addr = 0, cmd = 0;
  uint8_t b[6];
  for (int i = 0; i < 6; i++) b[i] = lsb >> (8 * i);

  switch (r.decode_type) {
    case NEC:
    case NEC_LIKE:
      if (r.bits == 32) {
        bool standard = (b[0] ^ b[1]) == 0xFF && (b[2] ^ b[3]) == 0xFF;
        name = standard ? "NEC" : "NECext";
        addr = standard ? b[0] : b[0] | b[1] << 8;
        cmd = standard ? b[2] : b[2] | b[3] << 8;
      }
      break;
    case SAMSUNG: name = "Samsung32", addr = b[0], cmd = b[2]; break;
    case SONY:
      name = r.bits == 12 ? "SIRC" : r.bits == 15 ? "SIRC15" : "SIRC20";
      cmd = lsb & 0x7F, addr = lsb >> 7;
      break;
    case RC5:
    case RC5X:
      addr = r.value >> 6 & 0x1F;
      cmd = (r.value & 0x3F) | (r.bits == 13 ? (r.value >> 12 & 1) << 6 : 0);
      name = cmd > 0x3F ? "RC5X" : "RC5";
      break;
    case RC6:
      if (r.bits == 20) name = "RC6", addr = r.value >> 8 & 0xFF, cmd = r.value & 0xFF;
      break;
    case PANASONIC:
      name = "Kaseikyo";
      addr = (uint32_t)(b[4] >> 6) << 24 | b[1] << 16 | b[0] << 8 | (b[2] & 0xF0) | (b[3] & 0x0F);
      cmd = b[3] >> 4 | (b[4] & 0x3F) << 4;
      break;
    default: break;
  }

  IRFrame f;
  if (!name || !irEncodeFlipper(name, addr, cmd, f)) return false;
  // The toggle bit says "new key press", it is not part of the command
  uint64_t toggle = f.type == RC5 ? 1ULL << 11 : f.type == RC6 ? 1ULL << 16 : 0;
  bool sameBits = f.bits == r.bits || f.type == RC5;
  if (!sameBits || f.data != (r.value & ~toggle)) return false;

  code.type = "parsed";
  code.protocol = name;
  code.address = irFieldText(addr);
  code.command = irFieldText(cmd);
  code.data = "";
  code.bits = 32;
  return true;
}

inline bool irCodeReady(const IRCode &c) {
  if (strcasecmp(c.type.c_str(), "raw") == 0) return c.data.length() > 0;
  return c.protocol.length() > 0 && (c.command.length() > 0 || c.data.length() > 0);
}

// Value of "key: value" when the line has that key
inline const char *irLineValue(const char *line, const char *key) {
  size_t n = strlen(key);
  if (strncmp(line, key, n) != 0 || line[n] != ':') return nullptr;
  line += n + 1;
  while (*line == ' ' || *line == '\t') line++;
  return line;
}

// True when `line` starts another signal and `c` is complete: use `c` before feeding the line
inline bool irLineEndsCode(const IRCode &c, const char *line) {
  return irCodeReady(c) && (line[0] == '#' || irLineValue(line, "name") || irLineValue(line, "type"));
}

// Feeds one line, already without spaces or line breaks at the end
inline void irFeedLine(IRCode &c, const char *line) {
  const char *v;
  if ((v = irLineValue(line, "name"))) {
    c = IRCode();
    c.name = v;
  } else if ((v = irLineValue(line, "type"))) c.type = v;
  else if ((v = irLineValue(line, "protocol"))) {
    // "protocol: RAW" + "RAW_Data:" is how the WebUI buffer writes raw signals
    if (strcasecmp(v, "raw") == 0) c.type = "raw";
    else c.protocol = v;
  } else if ((v = irLineValue(line, "address"))) c.address = v;
  else if ((v = irLineValue(line, "command"))) c.command = v;
  else if ((v = irLineValue(line, "frequency"))) c.frequency = atoi(v);
  else if ((v = irLineValue(line, "bits"))) c.bits = atoi(v);
  else if ((v = irLineValue(line, "data")) || (v = irLineValue(line, "value")) ||
           (v = irLineValue(line, "state")) || (v = irLineValue(line, "RAW_Data")))
    c.data = v;
}

// What the pulses and spaces of an unknown signal say about it
struct IRTimingAnalysis {
  uint32_t headerMark = 0, headerSpace = 0; // 0: the signal has no header
  uint32_t bitMark = 0;                     // most common pulse
  uint32_t zeroSpace = 0, oneSpace = 0;     // equal when the spaces carry no data
  uint16_t pulses = 0;
  bool spaceCoded = false; // data in the spaces (NEC, Samsung...); else in the pulses or phase
};

// Groups similar values (25% apart) and returns the averages from the most common to the least
inline std::vector<std::pair<uint32_t, uint16_t>> irClusters(const std::vector<uint16_t> &t, size_t first) {
  struct Group { uint32_t sum; uint16_t count; };
  std::vector<Group> groups;
  for (size_t i = first; i < t.size(); i += 2) {
    bool placed = false;
    for (Group &g : groups) {
      uint32_t average = g.sum / g.count;
      uint32_t distance = average > t[i] ? average - t[i] : t[i] - average;
      if (distance * 4 <= average) {
        g.sum += t[i], g.count++;
        placed = true;
        break;
      }
    }
    if (!placed) groups.push_back({t[i], 1});
  }
  std::vector<std::pair<uint32_t, uint16_t>> result;
  for (const Group &g : groups) result.push_back({g.sum / g.count, g.count});
  std::stable_sort(result.begin(), result.end(),
                   [](const auto &a, const auto &b) { return a.second > b.second; });
  return result;
}

inline bool irAnalyze(const std::vector<uint16_t> &t, IRTimingAnalysis &a) {
  a = IRTimingAnalysis();
  if (t.size() < 7) return false;
  a.pulses = (t.size() + 1) / 2;
  auto marks = irClusters(t, 0), spaces = irClusters(t, 1);
  a.bitMark = marks[0].first;
  if (t[0] > a.bitMark * 2) a.headerMark = t[0], a.headerSpace = t[1];
  a.zeroSpace = a.oneSpace = spaces[0].first;
  if (spaces.size() > 1 && spaces[1].second > 1) {
    a.zeroSpace = std::min(spaces[0].first, spaces[1].first);
    a.oneSpace = std::max(spaces[0].first, spaces[1].first);
  }
  a.spaceCoded = a.oneSpace > a.zeroSpace && (marks.size() == 1 || marks[1].second <= 2);
  return true;
}

#endif
