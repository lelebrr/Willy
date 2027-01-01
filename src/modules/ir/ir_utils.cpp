#include "ir_utils.h"
#include "core/display.h"
#include "core/sd_functions.h"
#include "ir_config.h"
#include "ys_irtm.h"
#include <SD.h>
#include <driver/gpio.h>

void setup_ir_pin(int pin, uint8_t mode) {
    if (willyConfigPins.SDCARD_bus.checkConflict(pin)) sdcardSPI.end();
    gpio_reset_pin((gpio_num_t)pin);
    pinMode(pin, mode);
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// Which module is connected

static int8_t detectedYs = -1;

void irForgetModule() {
    ysIrtm.end();
    detectedYs = -1;
}

bool irUsesYsModule() {
    IRModule module = irConfiguration().module;
    if (module != IR_MODULE_AUTO) return module == IR_MODULE_YS;
    if (detectedYs < 0) {
        detectedYs = ysIrtm.detect();
        ysIrtm.end();
        Serial.printf("[IR] Modulo: %s\n", detectedYs ? "YS-IRTM (serial)" : "LED e receptor");
    }
    return detectedYs;
}

bool irNeedsLed() {
    if (!irUsesYsModule()) return true;
    displayError("YS-IRTM so faz NEC. Aqui precisa de LED IR e receptor", true);
    return false;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// Sending

WillyIRsend::WillyIRsend() : IRsend(willyConfigPins.irTx) {}

void WillyIRsend::begin() {
    const IRConfig &cfg = irConfiguration();
    setup_ir_pin(willyConfigPins.irTx, OUTPUT);
    bool strong = cfg.advanced() && cfg.powerMode != IR_POWER_NORMAL;
    gpio_set_drive_capability(
        (gpio_num_t)willyConfigPins.irTx, strong ? GPIO_DRIVE_CAP_3 : GPIO_DRIVE_CAP_DEFAULT
    );
    IRsend::begin();
}

void WillyIRsend::end() { digitalWrite(willyConfigPins.irTx, LED_OFF); }

void WillyIRsend::enableIROut(uint32_t freq, uint8_t duty) {
    const IRConfig &cfg = irConfiguration();
    if (cfg.advanced()) {
        if (cfg.frequency == IR_FREQ_CUSTOM) freq = cfg.customFrequencyHz;
        else if (cfg.frequency != IR_FREQ_AUTO) freq = cfg.frequency * 1000UL;
        if (cfg.dutyCycle == IR_DUTY_CUSTOM) duty = cfg.customDutyCycle;
        else if (cfg.dutyCycle != IR_DUTY_AUTO) duty = cfg.dutyCycle;
        if (cfg.powerMode == IR_POWER_BOOST) duty = 50;
    }
    IRsend::enableIROut(freq, duty);
}

void WillyIRsend::wake() {
    const IRConfig &cfg = irConfiguration();
    if (!cfg.advanced() || cfg.preambleMode == IR_PREAMBLE_STANDARD) return;
    enableIROut(38);
    for (int i = cfg.preambleMode == IR_PREAMBLE_LONG ? 1 : 3; i > 0; i--) {
        mark(560);
        space(30000); // longer than the gap of any signal: the receiver starts over
    }
}

static bool sendByYs(const IRFrame &frame, uint8_t extraRepeats) {
    uint32_t lsb = reverseBits(frame.data, 32);
    uint8_t command = lsb >> 16;
    // The module computes the last byte by itself
    if (frame.type != NEC || frame.bits != 32 || (uint8_t)(lsb >> 24) != (uint8_t)~command) return false;
    for (int i = 0; i <= extraRepeats; i++) {
        if (!ysIrtm.send(lsb, lsb >> 8, command)) return false;
    }
    return true;
}

bool irSendFrame(IRFrame frame, uint8_t extraRepeats) {
    if (irUsesYsModule()) return sendByYs(frame, extraRepeats);

    // RC5 and RC6 receivers take a signal with the same toggle as the same key still held
    static bool toggle = false;
    toggle = !toggle;
    if (toggle && frame.type == RC5) frame.data ^= 1ULL << 11;
    if (toggle && frame.type == RC6 && frame.bits == 20) frame.data ^= 1ULL << 16;

    WillyIRsend tx;
    tx.begin();
    tx.wake();
    bool ok = true;
    for (int i = 0; ok && i <= extraRepeats; i++) ok = irTransmit(tx, frame);
    tx.end();
    return ok;
}

bool irSendRaw(const std::vector<uint16_t> &timings, uint16_t frequency, uint8_t extraRepeats) {
    if (irUsesYsModule() || timings.empty()) return false;
    WillyIRsend tx;
    tx.begin();
    tx.wake();
    for (int i = 0; i <= extraRepeats; i++) {
        tx.sendRaw(timings.data(), timings.size(), frequency ? frequency : 38000);
        // A capture has no silence at the end: without it two repeats become one long signal
        if (i < extraRepeats) tx.space(40000);
    }
    tx.end();
    return true;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// Receiving

void WillyIRrecv::begin() {
    if (irUsesYsModule()) {
        ysIrtm.begin();
        return;
    }
    if (_rx) return;
    setup_ir_pin(willyConfigPins.irRx, INPUT_PULLUP);
    // 1024 timings fit the longest A/C remotes, 50 ms joins the parts they send
    _rx = new IRrecv(willyConfigPins.irRx, 1024, 50, true);
    _rx->enableIRIn(true);
}

void WillyIRrecv::end() {
    ysIrtm.end();
    delete _rx; // also detaches the interrupt and frees the timer
    _rx = nullptr;
}

void WillyIRrecv::resume() {
    if (_rx) _rx->resume();
}

bool WillyIRrecv::decode(decode_results *r) {
    if (!_rx) {
        uint8_t b[3];
        if (!ysIrtm.receive(b)) return false;
        uint32_t lsb = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)(uint8_t)~b[2] << 24;
        r->decode_type = NEC;
        r->bits = 32;
        r->value = reverseBits(lsb, 32);
        r->address = b[0] | b[1] << 8;
        r->command = b[2];
        r->rawlen = 0;
        r->overflow = r->repeat = false;
        return true;
    }
    if (!_rx->decode(r)) return false;
    if (!isNoise(*r)) return true;
    _rx->resume();
    return false;
}

bool WillyIRrecv::isNoise(const decode_results &r) const {
    if (r.repeat && r.bits == 0) return true; // "key still held" of NEC: it has no data
    const IRConfig &cfg = irConfiguration();
    if (!cfg.advanced() || cfg.noiseFilter == IR_FILTER_OFF) return false;
    static const uint8_t minPulseUs[] = {0, 50, 100, 200};
    static const uint8_t minLength[] = {0, 10, 16, 24};
    if (r.decode_type == UNKNOWN && r.rawlen < minLength[cfg.noiseFilter]) return true;
    for (uint16_t i = 1; i < r.rawlen; i++) {
        if (r.rawbuf[i] * kRawTick < minPulseUs[cfg.noiseFilter]) return true;
    }
    return cfg.noiseFilter == IR_FILTER_AGGRESSIVE && r.repeat;
}

std::vector<uint16_t> irTimings(const decode_results &r) {
    std::vector<uint16_t> timings;
    if (r.rawlen < 2) return timings;
    timings.reserve(r.rawlen - 1);
    // rawbuf counts ticks of kRawTick us, and index 0 is the silence before the signal
    for (uint16_t i = 1; i < r.rawlen; i++) {
        timings.push_back(min((uint32_t)r.rawbuf[i] * kRawTick, (uint32_t)UINT16_MAX));
    }
    return timings;
}

IRCode irCodeFromResult(const decode_results &r, bool forceRaw) {
    IRCode code;
    if (irDecodeFlipper(r, code) && (!forceRaw || r.rawlen < 2)) return code;
    code = IRCode();
    code.type = "raw";
    code.frequency = 38000; // the receiver removes the carrier: it can't be measured
    std::vector<uint16_t> timings = irTimings(r);
    code.data.reserve(timings.size() * 5);
    for (uint16_t us : timings) {
        if (code.data.length()) code.data += ' ';
        code.data += us;
    }
    return code;
}

String irCodeToText(const IRCode &code) {
    String text = "name: " + code.name + "\ntype: " + code.type + "\n";
    if (code.type == "raw") {
        text += "frequency: " + String(code.frequency) + "\nduty_cycle: 0.330000\ndata: " + code.data + "\n";
    } else {
        text += "protocol: " + code.protocol + "\naddress: " + code.address + "\ncommand: " + code.command + "\n";
        if (code.data.length()) {
            bool state = hasACState(strToDecodeType(code.protocol.c_str()));
            text += "bits: " + String(code.bits) + (state ? "\nstate: " : "\nvalue: ") + code.data + "\n";
        }
    }
    return text + "#\n";
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// Files

bool irStorage(FS *&fs) {
    if (setupSdCard()) {
        fs = &SD;
        return true;
    }
    displayWarning("Sem cartao SD: usando a memoria interna", true);
    if (!checkLittleFsSize()) return false;
    fs = &LittleFS;
    return true;
}

bool irAppendSignal(FS *fs, const String &name, const IRCode &code) {
    if (!fs->exists("/WillyIR")) fs->mkdir("/WillyIR");
    String path = "/WillyIR/" + name + ".ir";
    bool isNew = !fs->exists(path);
    File file = fs->open(path, FILE_APPEND);
    if (!file) return false;
    String text = (isNew ? "Filetype: IR signals file\nVersion: 1\n#\n" : "") + irCodeToText(code);
    bool ok = file.print(text) == text.length();
    file.close();
    return ok;
}

void irListFiles(FS *fs, const String &folder, std::vector<String> &files, int depth) {
    File dir = fs->open(folder);
    if (!dir || !dir.isDirectory()) return;
    bool isDir;
    for (String path = dir.getNextFileName(&isDir); path.length(); path = dir.getNextFileName(&isDir)) {
        if (isDir) {
            if (depth < 5) irListFiles(fs, path, files, depth + 1);
        } else if (path.endsWith(".ir")) files.push_back(path);
    }
}
