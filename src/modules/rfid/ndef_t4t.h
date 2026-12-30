#ifndef __NDEF_T4T_H__
#define __NDEF_T4T_H__

#include <algorithm>
#include <stddef.h>
#include <stdint.h>
#include <string_view>

// Read-only NFC Forum Type 4 Tag that holds one URL.
// constexpr on purpose: tools/test_ndef_t4t.cpp checks it with the compiler alone.
class NdefUrlTag {
public:
    static constexpr size_t MAX_URL = 200;
    static constexpr size_t MAX_READ = 0x3B; // same value as MLe in the capability container
    static constexpr size_t MAX_RESPONSE = MAX_READ + 2;

    constexpr explicit NdefUrlTag(std::string_view url) {
        const size_t len = std::min(url.size(), MAX_URL);
        const uint8_t header[] = {
            0x00, (uint8_t)(len + 5), // NLEN: size of the record below
            0xD1, 0x01, (uint8_t)(len + 1), 'U', 0x00 // short URI record, no prefix
        };
        std::copy_n(header, sizeof(header), _ndef);
        std::copy_n(url.data(), len, _ndef + sizeof(header));
        _ndefLen = sizeof(header) + len;
    }

    // Answers one APDU. `out` needs MAX_RESPONSE bytes; returns how many were used.
    constexpr size_t respond(const uint8_t *apdu, size_t len, uint8_t *out) {
        constexpr uint8_t app[] = {0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01};
        if (len < 4) return status(out, 0, 0x6700);

        if (apdu[1] == 0xA4) { // SELECT
            if (len < 5 || len < (size_t)5 + apdu[4]) return status(out, 0, 0x6700);
            const uint8_t *id = apdu + 5;
            if (apdu[2] == 0x04 && apdu[4] == sizeof(app) && std::equal(app, app + sizeof(app), id)) {
                _file = nullptr;
                return status(out, 0, 0x9000);
            }
            if (apdu[2] == 0x00 && apdu[4] == 2 && id[0] == 0xE1 && (id[1] == 0x03 || id[1] == 0x04)) {
                _file = id[1] == 0x03 ? _cc : _ndef;
                _fileLen = id[1] == 0x03 ? sizeof(_cc) : _ndefLen;
                return status(out, 0, 0x9000);
            }
            return status(out, 0, 0x6A82);
        }
        if (apdu[1] == 0xB0) { // READ BINARY
            if (!_file) return status(out, 0, 0x6986);
            size_t offset = (size_t)apdu[2] << 8 | apdu[3];
            if (offset > _fileLen) return status(out, 0, 0x6B00);
            size_t count = len > 4 && apdu[4] ? apdu[4] : MAX_READ;
            if (count > MAX_READ) count = MAX_READ;
            if (count > _fileLen - offset) count = _fileLen - offset;
            std::copy_n(_file + offset, count, out);
            return status(out, count, 0x9000);
        }
        return status(out, 0, 0x6D00);
    }

private:
    uint8_t _cc[15] = {
        0x00, 0x0F, 0x20, 0x00, MAX_READ, 0x00, 0x34, 0x04, 0x06, 0xE1, 0x04, 0x00, 0xFF, 0x00, 0xFF
    };
    uint8_t _ndef[7 + MAX_URL] = {};
    size_t _ndefLen = 0;
    const uint8_t *_file = nullptr;
    size_t _fileLen = 0;

    static constexpr size_t status(uint8_t *out, size_t at, uint16_t sw) {
        out[at] = sw >> 8;
        out[at + 1] = sw & 0xFF;
        return at + 2;
    }
};

#endif
