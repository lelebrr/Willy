// Testa src/modules/ir/ir_codec.h no computador, com os proprios codificadores e
// decodificadores da IRremoteESP8266 e com os .ir de sd_files.
//
// L=.pio/libdeps/willy_release/IRremoteESP8266
// g++ -std=c++17 -O1 -DUNIT_TEST -I$L/src -I$L/test -Isrc/modules/ir \
//     tools/test_ir_codec.cpp $L/src/*.cpp $L/src/locale/*.cpp -o /tmp/test_ir && /tmp/test_ir sd_files
#include "IRsend_test.h"
#include "ir_codec.h"
#include <assert.h>
#include <filesystem>
#include <fstream>
#include <map>

static IRsendTest tx(0);
static IRrecv rx(0);

// Sends with the library, receives with the library, compares
static bool roundTrip(const IRCode &code, IRCode &back) {
    IRFrame f;
    assert(irEncodeFlipper(code.protocol.c_str(), irFieldValue(code.address.c_str()),
                           irFieldValue(code.command.c_str()), f));
    tx.reset();
    assert(irTransmit(tx, f));
    tx.makeDecodeResult();
    if (f.rca) { // not decodable by the library: check the length of the signal
        return tx.last > 48;
    }
    if (!rx.decode(&tx.capture)) return false;
    return irDecodeFlipper(tx.capture, back);
}

static IRCode make(const char *protocol, uint32_t addr, uint32_t cmd) {
    return IRCode(protocol, irFieldText(addr), irFieldText(cmd));
}

static uint64_t encode(const char *protocol, uint32_t addr, uint32_t cmd) {
    IRFrame f;
    assert(irEncodeFlipper(protocol, addr, cmd, f));
    return f.data;
}

int main(int argc, char **argv) {
    // Well-known codes
    assert(encode("NEC", 0x04, 0x08) == 0x20DF10EF);          // LG power
    assert(encode("NECext", 0xC7EA, 0xE817) == 0x57E3E817);   // Roku power
    assert(encode("Samsung32", 0x07, 0x02) == 0xE0E040BF);    // Samsung power
    assert(encode("SIRC", 0x01, 0x15) == 0xA90);              // Sony power
    assert(encode("Kaseikyo", 0x200280, 0x3D0) == 0x40040100BCBD); // Panasonic power
    assert(irFieldValue("04000000") == 4 && irFieldValue("EA C7 00 00") == 0xC7EA);
    assert(irFieldText(0x200280) == "80 02 20 00");

    assert((irRawValues("9000 -4500  560 70000 ") == std::vector<uint16_t>{9000, 4500, 560, 65535}));
    assert((irRawValues("").empty()));

    // Parser: no '#' at the end, CRLF already cut, RAW buffer of the WebUI, comment inside a signal
    const char *lines[] = {"Filetype: IR signals file", "Version: 1", "#", "name: A", "# nota",
                           "type: parsed", "protocol: NEC", "address: 04 00 00 00",
                           "command: 08 00 00 00", "name: B", "type: raw", "frequency: 36000",
                           "data: 1 2 3", "type: parsed", "protocol: RAW", "RAW_Data: 4 5"};
    std::vector<IRCode> got;
    IRCode c;
    for (const char *l : lines) {
        if (irLineEndsCode(c, l)) got.push_back(c), c = IRCode();
        irFeedLine(c, l);
    }
    if (irCodeReady(c)) got.push_back(c);
    assert(got.size() == 3);
    assert(got[0].name == "A" && got[0].command == "08 00 00 00");
    assert(got[1].name == "B" && got[1].frequency == 36000 && got[1].data == "1 2 3");
    assert(got[2].data == "4 5");

    // Every Flipper protocol survives send + receive
    struct { const char *name; uint32_t addr, cmd; bool full; } cases[] = {
        {"NEC", 0x12, 0x34, true},       {"NECext", 0xC7EA, 0xE817, true},
        {"Samsung32", 0x07, 0x02, true}, {"SIRC", 0x01, 0x15, true},
        {"SIRC15", 0x97, 0x15, true},    {"SIRC20", 0x1A5A, 0x15, true},
        {"RC5", 0x05, 0x2C, true},       {"RC5X", 0x05, 0x6C, true},
        {"RC6", 0x00, 0x0C, true},       {"Kaseikyo", 0x200280, 0x3D0, true},
        {"RCA", 0x0F, 0x54, false},
    };
    for (auto &t : cases) {
        IRCode back, code = make(t.name, t.addr, t.cmd);
        bool ok = roundTrip(code, back);
        if (!ok || (t.full && (back.protocol != t.name || back.address != code.address ||
                               back.command != code.command))) {
            printf("FALHOU %s -> %s %s %s (tipo %d, %d bits, %llx)\n", t.name, back.protocol.c_str(),
                   back.address.c_str(), back.command.c_str(), tx.capture.decode_type,
                   tx.capture.bits, (unsigned long long)tx.capture.value);
            return 1;
        }
    }
    // These go out, but the library has its own way to read them back
    for (const char *name : {"NEC42", "NEC42ext", "Pioneer"}) {
        IRFrame f;
        assert(irEncodeFlipper(name, 0x12, 0x34, f));
        tx.reset();
        assert(irTransmit(tx, f) && tx.last > 80);
    }

    // Timing analysis of a real NEC signal and of a Sony one, which has the data in the pulses
    IRTimingAnalysis a;
    auto timings = [](const char *protocol, uint32_t addr, uint32_t cmd) {
        IRFrame f;
        irEncodeFlipper(protocol, addr, cmd, f);
        tx.reset();
        irTransmit(tx, f);
        return std::vector<uint16_t>(tx.output, tx.output + tx.last);
    };
    assert(irAnalyze(timings("NEC", 4, 8), a) && a.spaceCoded && a.headerMark > 8500 && a.headerSpace > 4200);
    assert(a.bitMark > 500 && a.bitMark < 620 && a.zeroSpace < 620 && a.oneSpace > 1600);
    assert(irAnalyze(timings("SIRC", 1, 0x15), a) && !a.spaceCoded);
    assert(!irAnalyze({9000, 2250, 560}, a));

    // The real files
    if (argc > 1) {
        std::map<std::string, std::pair<int, int>> stats;
        int raw = 0, files = 0, unknown = 0;
        for (auto &e : std::filesystem::recursive_directory_iterator(argv[1])) {
            if (e.path().extension() != ".ir") continue;
            files++;
            std::ifstream in(e.path());
            std::string line;
            IRCode cur;
            auto use = [&]() {
                if (cur.type == "raw") {
                    raw++;
                    assert(irRawValues(cur.data.c_str()).size() > 2);
                    return;
                }
                IRFrame f;
                if (!irEncodeFlipper(cur.protocol.c_str(), 0, 0, f)) {
                    unknown++;
                    printf("protocolo desconhecido: %s em %s\n", cur.protocol.c_str(), e.path().c_str());
                    return;
                }
                IRCode back;
                auto &s = stats[cur.protocol];
                s.first++;
                if (roundTrip(cur, back) &&
                    (f.rca || (irFieldValue(back.command.c_str()) == irFieldValue(cur.command.c_str()) &&
                               irFieldValue(back.address.c_str()) == irFieldValue(cur.address.c_str()))))
                    s.second++;
                else if (s.first - s.second <= 3)
                    printf("  %s %s %s %s -> %s %s %s\n", e.path().filename().c_str(), cur.protocol.c_str(),
                           cur.address.c_str(), cur.command.c_str(), back.protocol.c_str(),
                           back.address.c_str(), back.command.c_str());
            };
            while (std::getline(in, line)) {
                while (!line.empty() && isspace((unsigned char)line.back())) line.pop_back();
                if (irLineEndsCode(cur, line.c_str())) use(), cur = IRCode();
                irFeedLine(cur, line.c_str());
            }
            if (irCodeReady(cur)) use();
        }
        printf("%d arquivos, %d RAW, %d desconhecidos\n", files, raw, unknown);
        for (auto &s : stats) printf("%-10s %d/%d\n", s.first.c_str(), s.second.second, s.second.first);
    }
    puts("ok");
}
