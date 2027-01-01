#include "ys_irtm.h"
#include "globals.h"

// 0xFA reaches the module even if its address was changed from the default 0xA1
static constexpr uint8_t YS_ANY_ADDRESS = 0xFA;

void YS_IRTM::begin() {
    if (_running) return;
    _serial.begin(9600, SERIAL_8N1, willyConfigPins.irRx, willyConfigPins.irTx);
    _running = true;
}

void YS_IRTM::end() {
    if (!_running) return;
    _serial.end();
    _running = false;
}

bool YS_IRTM::request(uint8_t command, uint8_t d1, uint8_t d2, uint8_t d3) {
    begin();
    while (_serial.available()) _serial.read();
    const uint8_t packet[5] = {YS_ANY_ADDRESS, command, d1, d2, d3};
    _serial.write(packet, sizeof(packet));
    _serial.flush();
    // The module answers with the command byte
    for (uint32_t start = millis(); millis() - start < 300;) {
        if (_serial.available() && _serial.read() == command) return true;
        delay(2);
    }
    return false;
}

// 0xF3 0x02 sets 9600 baud, which is the speed already in use
bool YS_IRTM::detect() { return request(0xF3, 0x02, 0, 0); }

bool YS_IRTM::send(uint8_t addr0, uint8_t addr1, uint8_t command) {
    return request(0xF1, addr0, addr1, command);
}

bool YS_IRTM::receive(uint8_t bytes[3]) {
    begin();
    if (_serial.available() < 3) return false;
    for (int i = 0; i < 3; i++) bytes[i] = _serial.read();
    return true;
}

YS_IRTM ysIrtm;
