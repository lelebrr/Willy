// g++ -std=gnu++17 tools/test_tag_layout.cpp -o test_tag_layout && ./test_tag_layout
#include "../src/modules/rfid/tag_layout.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <vector>

using namespace TagLayout;

static std::string text(std::vector<uint8_t> bytes) { return ndefText(bytes.data(), bytes.size()); }

int main() {
    // The big sectors of a 4K have one trailer every 16 blocks, not every 4
    int trailers = 0;
    for (int b = 0; b < 256; b++) {
        const int s = sectorOf(b);
        assert(b >= firstBlock(s) && b < firstBlock(s) + sectorSize(s));
        trailers += isTrailer(b);
    }
    assert(trailers == 40 && !isTrailer(131) && isTrailer(143) && isTrailer(63));

    // Lock and password pages stay outside the user memory
    assert(userEnd(45) == 40 && userEnd(135) == 130 && userEnd(231) == 226);
    assert(userEnd(20) == 16 && userEnd(41) == 36 && userEnd(60) == 16);
    const uint8_t cc[] = {0xE1, 0x10, 0x12, 0x00};
    assert(userEnd(47, cc) == 40 && userEnd(0) == 0 && userEnd(10, cc) == 10);

    const uint8_t factory[16] = {0, 0, 0, 0, 0, 0, 0xFF, 0x07, 0x80, 0x69};
    const uint8_t secured[16] = {0, 0, 0, 0, 0, 0, 0x78, 0x77, 0x88, 0x69}; // C1C2C3 = 011
    assert(!trailerComplete(factory)); // key A unknown
    uint8_t copy[16];
    memcpy(copy, secured, 16);
    copy[0] = 1;
    assert(!trailerComplete(copy)); // hidden key B
    copy[15] = 1;
    assert(trailerComplete(copy));
    copy[6] ^= 0x10; // inconsistent access bits would kill the sector
    assert(!trailerComplete(copy));
    assert(keyBReadable(factory) && !keyBReadable(secured));

    assert(text({0x03, 0x08, 0xD1, 0x01, 0x04, 'U', 0x04, 'a', '.', 'b', 0xFE}) == "URL: https://a.b\n");
    assert(text({0x01, 0x03, 0xA0, 0x0C, 0x34, 0x03, 0x09, 0xD1, 0x01, 0x05, 'T', 0x02, 'p', 't', 'o', 'i'}) ==
           "Texto: oi\n");
    assert(text({0x03, 0x00, 0xFE}).empty());

    const std::string wifi = wifiCredential("rede", "senha123");
    assert(wifi.size() == 51 && wifi[0] == 0x10 && wifi[1] == 0x0E && wifi[3] == 47);
    assert(wifi.find("rede") == 13 && wifi.find("senha123") != std::string::npos);
    assert(wifiCredential(std::string(32, 'a'), std::string(63, 'b')).size() + 22 <= 180);
    assert(text({}).empty());
    assert(text({0x03, 0x20, 0xD1, 0x01}).empty());                          // longer than the tag
    assert(text({0x03, 0x05, 0xD1, 0x01, 0xF0, 'U', 0x04}).empty());         // payload past the message
    assert(text({0x03, 0x06, 0xC1, 0x01, 0xFF, 0xFF, 0xFF, 0xFF}).empty());  // huge long record
    assert(text({0x03, 0x05, 0xD1, 0x01, 0x01, 'T', 0x3F}).find("Texto") == std::string::npos);
    puts("ok");
}
