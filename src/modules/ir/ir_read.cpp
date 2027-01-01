/**
 * @file ir_read.cpp
 * @author @im.nix (https://github.com/Niximkk)
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Read IR signals
 * @version 0.2
 * @date 2024-08-03
 */

#include "ir_read.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"
#include "core/willy_serial_cmds.h"
#include "globals.h"
#include "ir_utils.h"
#include "willy_logger.h"

IrRead::IrRead(bool headless_mode, bool raw_mode) {
  headless = headless_mode;
  raw = raw_mode;
  setup();
}

void IrRead::setup() {
#ifdef USE_BOOST /// ENABLE 5V OUTPUT
  PPM.enableOTG();
#endif

  // Checks if irRx pin is properly set
  const std::vector<std::pair<String, int>> pins = {IR_RX_PINS};
  int count = 0;
  for (auto pin : pins) {
    if (pin.second == willyConfigPins.irRx)
      count++;
  }
  if (count == 0)
    gsetIrRxPin(true); // Open dialog to choose irRx pin

  irrecv.begin(); // only after the pin is chosen
  if (headless)
    return;
  // else
  returnToMenu = true; // make sure menu is redrawn when quitting in any point
  std::vector<Option> quickRemoteOptions = {
      {"TV",
       [&]() {
         quickMode = true;
         quickButtons = quickButtonsTV;
         begin();
         return loop();
       }},
      {"AC",
       [&]() {
         quickMode = true;
         quickButtons = quickButtonsAC;
         begin();
         return loop();
       }},
      {"SOUND",
       [&]() {
         quickMode = true;
         quickButtons = quickButtonsSOUND;
         begin();
         return loop();
       }},
      {"LED STRIP",
       [&]() {
         quickMode = true;
         quickButtons = quickButtonsLED;
         begin();
         return loop();
       }},
  };
  options = {
      {"Leitura Custom",
       [&]() {
         begin();
         return loop();
       }},
      {"Config Controle Rapido  ",
       [&]() {
         loopOptions(quickRemoteOptions);
       }},
      {"Menu", yield},
  };
  loopOptions(options);
}

void IrRead::loop() {
  if (serialcmdsTaskHandle != NULL)
    vTaskSuspend(serialcmdsTaskHandle);
  while (!check(EscPress)) {
    if (check(NextPress))
      save_signal();
    if (quickMode && button_pos == (int)quickButtons.size()) {
      save_device();
      button_pos = 0;
      begin();
    }
    if (check(SelPress))
      save_device();
    if (check(PrevPress))
      discard_signal();
    if (check(UpPress) || check(DownPress))
      toggle_raw();

    read_signal();
    delay(5);
  }
  // nothing captured is lost by leaving
  if (signals_read > 0)
    save_device();

  if (serialcmdsTaskHandle != NULL)
    vTaskResume(serialcmdsTaskHandle);
  returnToMenu = true;
  irrecv.end();
#ifdef USE_BOOST /// DISABLE 5V OUTPUT
  PPM.disableOTG();
#endif
}

void IrRead::begin() {
  _read_signal = false;

  display_banner();
  if (quickMode) {
    padprintln("Aguardando sinal do botao: " + quickButtons[button_pos]);
  } else {
    padprintln("Aguardando sinal...");
  }

  tft.println("");
  display_btn_options();

  delay(300);
  irrecv.resume();
}

void IrRead::cls() {
  drawMainBorder();
  tft.setCursor(10, 28);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
}

void IrRead::display_banner() {
  cls();
  tft.setTextSize(FM);
  padprintln("Ler IR");

  tft.setTextSize(FP);
  padprintln("--------------");
  padprintln("Sinais capturados: " + String(signals_read));
  tft.println("");
}

void IrRead::display_btn_options() {
  tft.println("");
  tft.println("");
  if (_read_signal) {
    padprintln("Pressione [PREV] p/ descartar");
    padprintln("Pressione [NEXT] p/ salvar");
    if (irrecv.hasTimings())
      padprintln("[CIMA/BAIXO] muda RAW/decodificado");
  }
  if (signals_read > 0) {
    padprintln("Pressione [OK]   p/ salvar disp");
  }
  padprintln("Pressione [ESC]  p/ sair");
}

void IrRead::read_signal() {
  if (_read_signal || !irrecv.decode(&results))
    return;

  if (results.overflow) {
    displayWarning("Sinal longo demais, tente de novo", true);
    begin();
    return;
  }
  _read_signal = true;
  raw = false;
  show_signal();
  willyLogger.logIR(results.value, results.decode_type, results.bits, code.type == "raw");
  delay(500);
}

void IrRead::show_signal() {
  code = irCodeFromResult(results, raw);
  display_banner();
  if (code.type == "raw") {
    padprintln("RAW, " + String(results.rawlen - 1) + " tempos");
    if (results.decode_type != decode_type_t::UNKNOWN)
      padprintln("Parece: " + typeToString(results.decode_type));
    padprintln(code.data.substring(0, 45) + (code.data.length() > 45 ? "..." : ""));
  } else {
    padprintln("Protocolo: " + code.protocol);
    padprintln("Endereco:  " + code.address);
    padprintln("Comando:   " + code.command);
  }
  display_btn_options();
}

void IrRead::toggle_raw() {
  // Only for what the library decoded: the unknown ones are always raw
  if (!_read_signal || !irrecv.hasTimings())
    return;
  raw = !raw;
  show_signal();
  delay(200);
}

void IrRead::discard_signal() {
  if (!_read_signal)
    return;
  begin();
}

void IrRead::save_signal() {
  if (!_read_signal)
    return;
  if (quickMode) {
    code.name = quickButtons[button_pos];
  } else {
    code.name = keyboard("Btn" + String(signals_read), 30, "Nome do botao:");
    if (code.name == "\x1B" || code.name == "") { // cancelled: the signal is still there
      show_signal();
      return;
    }
  }
  strDeviceContent += irCodeToText(code);
  signals_read++;
  if (quickMode && ++button_pos == (int)quickButtons.size())
    return; // loop() saves the device
  discard_signal();
  delay(100);
}

void IrRead::save_device() {
  if (signals_read == 0)
    return;

  String filename = keyboard("MeuControle", 30, "Nome do arquivo:");
  if (filename == "\x1B" || filename == "") {
    bool discard = false;
    options = {
        {"Salvar com nome automatico", yield},
        {"Descartar " + String(signals_read) + " sinais", [&]() { discard = true; }},
    };
    loopOptions(options);
    if (!discard) {
      filename = "controle_" + String(millis()); // never loses what was captured
    } else {
      signals_read = 0;
      strDeviceContent = "";
      begin();
      return;
    }
  }

  display_banner();

  FS *fs = nullptr;
  if (!irStorage(fs)) {
    displayError("Sem armazenamento disponivel", true);
  } else if (write_file(filename, fs)) {
    displaySuccess("Salvo no " + String((fs == &SD) ? "cartao SD" : "LittleFS"), true);
    signals_read = 0;
    strDeviceContent = "";
  } else {
    displayError("Erro ao gravar o arquivo", true);
  }

  begin();
}

// Protocols the Flipper does not know: name of the library and the value or A/C state
static IRCode libraryCode(const decode_results &r) {
  IRCode code;
  code.type = "parsed";
  code.protocol = typeToString(r.decode_type);
  code.bits = r.bits;
  const bool isState = hasACState(r.decode_type);
  for (int i = 0; i < (r.bits + 7) / 8; i++) {
    uint8_t byte = isState ? r.state[i] : r.value >> (8 * ((r.bits + 7) / 8 - 1 - i));
    char text[4];
    snprintf(text, sizeof(text), i ? " %02X" : "%02X", byte);
    code.data += text;
  }
  return code;
}

String IrRead::loop_headless(int timeout_s) {
  const uint32_t start = millis();
  while (!irrecv.decode(&results)) {
    if (millis() - start >= timeout_s * 1000UL) {
      Serial.println("timeout");
      return ""; // nothing received
    }
    delay(10);
  }

  if (!raw && results.decode_type == decode_type_t::UNKNOWN) {
    Serial.println("# decoding failed, try raw mode");
    return "";
  }

  if (results.overflow)
    Serial.println("# buffer overflow, truncated data");
  if (results.repeat)
    Serial.println("# repeat signal detected");

  code = irCodeFromResult(results, raw);
  if (!raw && code.type == "raw")
    code = libraryCode(results);
  irrecv.end();

  code.name = "Unknown";
  return "Filetype: IR signals file\nVersion: 1\n#\n#\n" + irCodeToText(code);
}

bool IrRead::write_file(String filename, FS *fs) {
  if (fs == nullptr)
    return false;

  if (!(*fs).exists("/WillyIR"))
    (*fs).mkdir("/WillyIR");

  while ((*fs).exists("/WillyIR/" + filename + ".ir")) {
    int ch = 1;
    int i = 1;

    displayWarning("O arquivo \"" + String(filename) + "\" ja existe", true);
    display_banner();

    // ask to choose one
    options = {
        {"Add numero", [&]() { ch = 1; }},
        {"Sobrescrever ", [&]() { ch = 2; }},
        {"Mudar nome", [&]() { ch = 3; }},
    };

    loopOptions(options);

    switch (ch) {
    case 1:
      filename += "_";
      while ((*fs).exists("/WillyIR/" + filename + String(i) + ".ir"))
        i++;
      filename += String(i);
      break;
    case 2:
      (*fs).remove("/WillyIR/" + filename + ".ir");
      break;
    case 3:
      {
        String typed = keyboard(filename, 30, "Nome do arquivo:");
        if (typed != "\x1B" && typed != "")
          filename = typed;
      }
      display_banner();
      break;
    }
  }

  File file = (*fs).open("/WillyIR/" + filename + ".ir", FILE_WRITE);

  if (!file) {
    return false;
  }

  String content = "Filetype: IR signals file\nVersion: 1\n#\n# " + filename + "\n" + strDeviceContent;
  bool ok = file.print(content) == content.length(); // a full card writes less
  file.close();
  return ok;
}
