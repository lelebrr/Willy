#ifndef __TAG_DUMP_H__
#define __TAG_DUMP_H__

#include <Arduino.h>
#include <array>
#include <vector>

// The "Page N: 00 11 ..." text of a tag memory, shared by every reader

// Hex text to bytes, spaces allowed. Returns the size, or -1 when it is not
// valid hex or does not fit.
inline int parse_hex(String text, byte *out, int capacity) {
  text.replace(" ", "");
  text.trim();
  const int size = text.length() / 2;
  if (text.length() % 2 || size > capacity)
    return -1;
  for (char c : text)
    if (!isxdigit(c))
      return -1;
  for (int i = 0; i < size; i++)
    out[i] = strtoul(text.substring(i * 2, i * 2 + 2).c_str(), NULL, 16);
  return size;
}

// "Page 4: 01 02 03 04" or "Block 4: ...". Returns the data size, -1 on error.
inline int parse_page(const String &line, int &page, byte *data) {
  const int colon = line.indexOf(':');
  const int space = line.indexOf(' ');
  if (space < 0 || colon <= space + 1 || !isdigit(line[space + 1]))
    return -1;
  page = line.substring(space + 1, colon).toInt();
  return page > 255 ? -1 : parse_hex(line.substring(colon + 1), data, 16);
}

// Calls action(page, data, size) for each page of the dump until it is false
template <typename Action>
void for_each_page(const String &dump, Action action) {
  int start = 0;
  while (start < (int)dump.length()) {
    int end = dump.indexOf('\n', start);
    if (end < 0)
      end = dump.length();
    int page;
    byte data[16];
    const int size = parse_page(dump.substring(start, end), page, data);
    if (size > 0 && !action(page, data, size))
      return;
    start = end + 1;
  }
}

// Default MIFARE Classic keys followed by the ones in the settings
std::vector<std::array<byte, 6>> known_mifare_keys();

#endif
