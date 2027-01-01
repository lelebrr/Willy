#include "globals.h"
#include "ir_codec.h"
#include <Arduino.h>
#include <FS.h>
#include <functional>

// Custom IR. All of them return false when the signal could not be sent
bool sendIRCommand(const IRCode *code, bool hideDefaultUI = false);
bool sendRawCommand(uint16_t frequency, const String &rawData, bool hideDefaultUI = false);
// Any protocol of IRremoteESP8266. value: hex number, or hex bytes for the A/C protocols
bool sendDecodedCommand(const String &protocol, const String &value, uint16_t bits = 32,
                        bool hideDefaultUI = false);
void otherIRcodes();
// Calls onCode for each signal of the file until it returns false
bool forEachIrCode(FS *fs, const String &filepath, const std::function<bool(const IRCode &)> &onCode);
bool txIrFile(FS *fs, String filepath, bool hideDefaultUI = false);
bool txIrData(const char *data, bool hideDefaultUI = false);
bool chooseCmdIrFile(FS *fs, String filepath);
