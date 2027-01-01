#include "custom_ir.h"
#include "TV-B-Gone.h" // for checkIrTxPin()
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"
#include "ir_utils.h"
#include <SD.h>

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Sending

static bool sendIR(const IRCode &code) {
  const uint8_t repeats = willyConfigPins.irTxRepeats;
  if (strcasecmp(code.type.c_str(), "raw") == 0)
    return irSendRaw(irRawValues(code.data.c_str()), code.frequency, repeats);

  IRFrame frame;
  // https://developer.flipper.net/flipperzero/doxygen/infrared_file_format.html
  if (irEncodeFlipper(code.protocol.c_str(), irFieldValue(code.address.c_str()),
                      irFieldValue(code.command.c_str()), frame) &&
      code.command.length() > 0)
    return irSendFrame(frame, repeats);

  // Other protocols of IRremoteESP8266, which are not in the Flipper file format
  decode_type_t type = strToDecodeType(code.protocol.c_str());
  if (type == decode_type_t::UNKNOWN || code.data.length() == 0)
    return false;
  if (!hasACState(type)) {
    String value = code.data;
    value.replace(" ", "");
    frame = IRFrame();
    frame.type = type;
    frame.data = strtoull(value.c_str(), nullptr, 16);
    frame.bits = code.bits;
    return irSendFrame(frame, repeats);
  }

  if (irUsesYsModule())
    return false;
  std::vector<uint8_t> state = irHexBytes(code.data.c_str());
  WillyIRsend tx;
  tx.begin();
  tx.wake();
  bool ok = true;
  for (int i = 0; ok && i <= repeats; i++)
    ok = tx.send(type, state.data(), state.size());
  tx.end();
  return ok;
}

bool sendIRCommand(const IRCode *code, bool hideDefaultUI) {
#ifdef USE_BOOST /// ENABLE 5V OUTPUT
  PPM.enableOTG();
#endif
  if (!hideDefaultUI)
    displayTextLine("Enviando..");
  bool ok = sendIR(*code);
#ifdef USE_BOOST /// DISABLE 5V OUTPUT
  PPM.disableOTG();
#endif
  Serial.printf("[IR] %s %s %s: %s\n", code->type.c_str(), code->protocol.c_str(),
                code->name.c_str(), ok ? "enviado" : "NAO enviado");
  if (!ok && !hideDefaultUI) {
    displayError(irUsesYsModule() ? "O YS-IRTM so envia NEC" : "Sinal nao suportado");
    delay(1000);
  }
  return ok;
}

bool sendRawCommand(uint16_t frequency, const String &rawData, bool hideDefaultUI) {
  IRCode code;
  code.type = "raw";
  code.frequency = frequency;
  code.data = rawData;
  return sendIRCommand(&code, hideDefaultUI);
}

bool sendDecodedCommand(const String &protocol, const String &value, uint16_t bits,
                        bool hideDefaultUI) {
  // without a command it never goes by the Flipper path, even if the name is the same
  IRCode code(protocol, "", "", value, bits);
  return sendIRCommand(&code, hideDefaultUI);
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Recent codes

static std::vector<IRCode> recent_ircodes;

static void addToRecentCodes(const IRCode &ircode) {
  for (const IRCode &recent : recent_ircodes) {
    if (recent.filepath == ircode.filepath)
      return;
  }
  recent_ircodes.insert(recent_ircodes.begin(), ircode);
  if (recent_ircodes.size() > 16)
    recent_ircodes.pop_back();
}

static void selectRecentIrMenu() {
  if (recent_ircodes.empty()) {
    displayInfo("Nenhum codigo usado ainda", true);
    return;
  }
  checkIrTxPin();
  const IRCode *selected = nullptr;
  std::vector<Option> recentOptions;
  for (const IRCode &recent : recent_ircodes)
    recentOptions.push_back({recent.filepath.c_str(), [&recent, &selected]() { selected = &recent; }});
  recentOptions.push_back({"Menu Principal", yield});

  int idx = 0;
  while (true) {
    selected = nullptr;
    idx = loopOptions(recentOptions, idx);
    if (!selected)
      return; // left the menu
    sendIRCommand(selected);
  }
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// .ir files

static bool isIrPaused(bool hideDefaultUI) {
  // OK pauses and continues, ESC stops. Returns true to stop
  if (check(EscPress))
    return true;
  if (!check(SelPress))
    return false;
  if (!hideDefaultUI)
    displayTextLine("Pausado: OK continua, ESC sai");
  while (true) {
    if (check(EscPress))
      return true;
    if (check(SelPress))
      break;
    delay(20);
  }
  if (!hideDefaultUI)
    displayTextLine("Rodando..");
  return false;
}

bool forEachIrCode(FS *fs, const String &filepath, const std::function<bool(const IRCode &)> &onCode) {
  File file = fs->open(filepath, FILE_READ);
  if (!file || file.isDirectory())
    return false;

  IRCode code;
  bool more = true;
  while (more && file.available()) {
    String line = file.readStringUntil('\n');
    line.trim();
    if (irLineEndsCode(code, line.c_str())) {
      more = onCode(code);
      code = IRCode();
    }
    irFeedLine(code, line.c_str());
  }
  // the last signal of the file may not have a '#' after it
  if (more && irCodeReady(code))
    onCode(code);
  file.close();
  return true;
}

bool txIrFile(FS *fs, String filepath, bool hideDefaultUI) {
  // SPAM all codes of the file
  int total = 0;
  if (!forEachIrCode(fs, filepath, [&](const IRCode &) { return ++total > 0; })) {
    Serial.println("Failed to open IR file.");
    if (!hideDefaultUI)
      displayError("Falha ao abrir o arquivo", true);
    return false;
  }
  Serial.printf("[IR] %s: %d codigos\n", filepath.c_str(), total);

  int done = 0, failed = 0;
  bool stopped = false;
  forEachIrCode(fs, filepath, [&](const IRCode &code) {
    if (!hideDefaultUI)
      progressHandler(++done, total, code.name);
    if (!sendIRCommand(&code, true))
      failed++;
    delay(60); // separates one command from the next
    return !(stopped = isIrPaused(hideDefaultUI));
  });

  if (!hideDefaultUI && !stopped) {
    if (failed)
      displayWarning(String(failed) + " de " + String(total) + " nao puderam ser enviados", true);
    else
      displaySuccess(String(total) + " enviados", true);
  }
  return failed < total;
}

bool txIrData(const char *data, bool hideDefaultUI) {
  // SPAM all codes from data string
  if (!data)
    return false;

  IRCode code;
  int sent = 0;
  auto sendCode = [&]() {
    if (sendIRCommand(&code, hideDefaultUI))
      sent++;
    delay(100);
  };
  while (*data) {
    const char *end = strchr(data, '\n');
    size_t length = end ? end - data : strlen(data);
    String line;
    line.concat(data, length);
    line.trim();
    if (irLineEndsCode(code, line.c_str())) {
      sendCode();
      code = IRCode();
    }
    irFeedLine(code, line.c_str());
    data += length + (end ? 1 : 0);
  }
  if (irCodeReady(code))
    sendCode();

  Serial.printf("Sent %d IR codes\n", sent);
  return sent > 0;
}

bool chooseCmdIrFile(FS *fs, String filepath) {
  // Mode to choose and send command by command
  static constexpr size_t MAX_CODES = 200; // shortcut: all in RAM, read on demand if files get bigger
  checkIrTxPin();
  returnToMenu = true;

  std::vector<IRCode> codes;
  String filename = filepath.substring(1 + filepath.lastIndexOf("/"));
  bool opened = forEachIrCode(fs, filepath, [&](const IRCode &code) {
    codes.push_back(code);
    if (codes.back().name == "")
      codes.back().name = "Sinal " + String(codes.size());
    codes.back().filepath = codes.back().name + " " + filename;
    return codes.size() < MAX_CODES;
  });
  if (!opened || codes.empty()) {
    displayError(opened ? "Nenhum sinal no arquivo" : "Falha ao abrir o arquivo", true);
    return false;
  }

  const IRCode *selected = nullptr;
  std::vector<Option> codeOptions;
  for (const IRCode &code : codes)
    codeOptions.push_back({code.name.c_str(), [&code, &selected]() { selected = &code; }});
  codeOptions.push_back({"Menu Principal", yield});

  int idx = 0;
  while (true) {
    selected = nullptr;
    idx = loopOptions(codeOptions, idx);
    if (!selected)
      return true; // left the menu
    sendIRCommand(selected);
    addToRecentCodes(*selected);
  }
}

void otherIRcodes() {
  checkIrTxPin();
  FS *fs = NULL;
  returnToMenu = true; // make sure menu is redrawn when quitting in any point

  options = {
      {"Recentes", selectRecentIrMenu},
      {"LittleFS", [&]() { fs = &LittleFS; }},
      {"Menu", yield},
  };
  if (setupSdCard())
    options.insert(options.begin(), {"Cartao SD", [&]() { fs = &SD; }});
  else
    displayWarning("Sem cartao SD", true);

  loopOptions(options);

  if (fs == NULL)
    return; // recent or menu was selected

  // select a file to tx
  if (!(*fs).exists("/WillyIR"))
    (*fs).mkdir("/WillyIR");
  String filepath = loopSD(*fs, true, "IR", "/WillyIR");
  if (filepath == "")
    return; //  cancelled

  options = {
      {"Escolher comando", [&]() { chooseCmdIrFile(fs, filepath); }},
      {"Enviar todos", [&]() { txIrFile(fs, filepath); }},
      {"Menu", yield},
  };
  loopOptions(options);
}
