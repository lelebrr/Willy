// Checked by the compiler alone, no need to run it:
//   xtensa-esp32s3-elf-g++ -std=gnu++20 -fsyntax-only tools/test_ndef_t4t.cpp
#include "../src/modules/rfid/ndef_t4t.h"

constexpr std::string_view URL =
    "https://exemplo.com/um/caminho/bem/longo/para/obrigar/o/celular/a/ler/a/tag/em/varios/pedacos/123456789";

constexpr bool ok(const uint8_t *out, size_t n) { return n >= 2 && out[n - 2] == 0x90 && out[n - 1] == 0x00; }

template <size_t N> constexpr size_t ask(NdefUrlTag &tag, uint8_t *out, const uint8_t (&apdu)[N]) {
    return tag.respond(apdu, N, out);
}

constexpr bool rejectsBadRequests() {
    NdefUrlTag tag(URL);
    uint8_t out[NdefUrlTag::MAX_RESPONSE] = {};
    if (ok(out, ask(tag, out, {0, 0xB0, 0, 0, 15}))) return false;            // nothing selected yet
    if (ok(out, ask(tag, out, {0, 0xA4, 0, 0x0C, 2, 0xE1}))) return false;    // truncated
    if (ok(out, ask(tag, out, {0, 0xA4, 0, 0x0C, 2, 0xE1, 5}))) return false; // unknown file
    if (!ok(out, ask(tag, out, {0, 0xA4, 0, 0x0C, 2, 0xE1, 4}))) return false;
    if (ok(out, ask(tag, out, {0, 0xB0, 0x7F, 0xFF, 10}))) return false; // past the end
    return !ok(out, ask(tag, out, {0, 0xD6, 0, 0, 1, 0}));               // write
}

constexpr bool phoneReadsUrl() {
    NdefUrlTag tag(URL);
    uint8_t out[NdefUrlTag::MAX_RESPONSE] = {};
    if (!ok(out, ask(tag, out, {0, 0xA4, 4, 0, 7, 0xD2, 0x76, 0, 0, 0x85, 1, 1, 0}))) return false;
    if (!ok(out, ask(tag, out, {0, 0xA4, 0, 0x0C, 2, 0xE1, 3}))) return false;
    if (ask(tag, out, {0, 0xB0, 0, 0, 15}) != 17 || out[1] != 15 || out[9] != 0xE1 || out[10] != 4) return false;
    if (!ok(out, ask(tag, out, {0, 0xA4, 0, 0x0C, 2, 0xE1, 4}))) return false;
    if (ask(tag, out, {0, 0xB0, 0, 0, 2}) != 4) return false;

    const size_t total = out[0] << 8 | out[1];
    if (total != URL.size() + 5) return false;
    uint8_t record[256] = {};
    for (size_t got = 0; got < total;) { // a phone reads the file in pieces
        const size_t n = ask(tag, out, {0, 0xB0, 0, (uint8_t)(2 + got), 0x3B});
        if (!ok(out, n) || n == 2) return false;
        for (size_t i = 0; i < n - 2; i++) record[got++] = out[i];
    }
    if (record[0] != 0xD1 || record[1] != 1 || record[2] != URL.size() + 1 || record[3] != 'U' || record[4] != 0)
        return false;
    for (size_t i = 0; i < URL.size(); i++)
        if (record[5 + i] != (uint8_t)URL[i]) return false;
    return true;
}

static_assert(rejectsBadRequests());
static_assert(phoneReadsUrl());
