#ifndef __IR_UTILS_H
#define __IR_UTILS_H
#include "globals.h"
#include "ir_codec.h"
#include <FS.h>

void setup_ir_pin(int pin, uint8_t mode);

// True when the YS-IRTM serial module is the one connected
bool irUsesYsModule();
// Warns and returns false when the function needs to control the LED, which the YS-IRTM does not allow
bool irNeedsLed();
// Forgets the detected module: call after changing pins or the module setting
void irForgetModule();

// IRsend on the configured pin, with the advanced settings
class WillyIRsend : public IRsend {
public:
    WillyIRsend();
    void begin();
    void end(); // LED off
    void wake(); // preamble, if configured
    // virtual in the library thanks to scripts/patch_library_conflicts.py
    void enableIROut(uint32_t freq, uint8_t duty = kDutyDefault) override;
};

// Receiver on the configured pin, LED receiver or YS-IRTM
class WillyIRrecv {
public:
    ~WillyIRrecv() { end(); }
    void begin();
    void end();
    bool decode(decode_results *results);
    void resume();
    // False for the YS-IRTM, which delivers only the decoded NEC
    bool hasTimings() const { return _rx != nullptr; }

private:
    bool isNoise(const decode_results &r) const;
    IRrecv *_rx = nullptr;
};

// Both send 1 + extraRepeats times. False when the module can't send that signal
bool irSendFrame(IRFrame frame, uint8_t extraRepeats = 0);
bool irSendRaw(const std::vector<uint16_t> &timings, uint16_t frequency, uint8_t extraRepeats = 0);

// Timings of the received signal in us, starting at the first mark
std::vector<uint16_t> irTimings(const decode_results &r);
// Fields for the .ir file: decoded when that rebuilds the same signal, raw otherwise
IRCode irCodeFromResult(const decode_results &r, bool forceRaw = false);
String irCodeToText(const IRCode &code);

// SD card, or internal memory after warning that the card is missing
bool irStorage(FS *&fs);
// Adds the signal to the end of /WillyIR/<name>.ir
bool irAppendSignal(FS *fs, const String &name, const IRCode &code);
// Every .ir file inside the folder and its subfolders
void irListFiles(FS *fs, const String &folder, std::vector<String> &files, int depth = 0);

#endif
