#include "nfc_advanced_atks.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"
#include "modules/rfid/PN532.h"
#include "modules/rfid/ndef_t4t.h"
#include "modules/rfid/tag_o_matic.h"
#include <map>

// These tools talk to the PN532 directly. Returns nullptr, with the error
// already on screen, when the configured module is another one or is missing.
static PN532 *openPn532() {
  PN532::CONNECTION_TYPE type;
  switch (willyConfigPins.rfidModule) {
  case PN532_I2C_MODULE:
    type = PN532::CONNECTION_TYPE::I2C;
    break;
#ifdef M5STICK
  case PN532_I2C_SPI_MODULE:
    type = PN532::CONNECTION_TYPE::I2C_SPI;
    break;
#endif
  case PN532_SPI_MODULE:
    type = PN532::CONNECTION_TYPE::SPI;
    break;
  default:
    displayError("Precisa do modulo PN532", true);
    return nullptr;
  }

  PN532 *module = new PN532(type);
  if (!module->begin()) {
    delete module;
    displayError("PN532 nao encontrado", true);
    return nullptr;
  }
  return module;
}

// Waits for an ISO14443-4 card and activates it for APDUs, false on [ESC]
static bool openIsoCard(Adafruit_PN532 &nfc) {
  uint8_t uid[10];
  uint8_t uidLength;
  while (!check(EscPress)) {
    // The short wait keeps [ESC] working: inListPassiveTarget blocks for 30 s
    if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength, 200) &&
        nfc.inListPassiveTarget())
      return true;
  }
  return false;
}

// Random commands against a card, counting the status words it answers. An
// instruction that is not "6D00" (not supported) exists in the card.
void APDUCommandFuzzer() {
  drawMainBorderWithTitle("APDU Fuzzer");
  printSubtitle("Aguardando Cartao ISO...");
  padprintln("Pressione [ESC] para terminar.");

  PN532 *nfcModule = openPn532();
  if (!nfcModule)
    return;

  struct Seen {
    uint32_t count;
    uint8_t apdu[4];
  };
  std::map<uint16_t, Seen> answers;
  uint32_t sent = 0;
  uint32_t failed = 0;

  if (openIsoCard(nfcModule->nfc)) {
    printCenterFootnote("Fuzzing Iniciado!");

    while (!check(EscPress)) {
      // CLA, INS, P1, P2, Lc, data
      uint8_t apdu[24];
      const uint8_t apduLen = 5 + esp_random() % 20;
      esp_fill_random(apdu, apduLen);
      apdu[4] = apduLen - 5;
      // PIN commands would use up the attempts and block the card
      if (apdu[1] == 0x20 || apdu[1] == 0x21 || apdu[1] == 0x24 ||
          apdu[1] == 0x2C)
        continue;

      uint8_t response[255];
      uint8_t responseLength = sizeof(response);
      sent++;
      if (nfcModule->nfc.inDataExchange(apdu, apduLen, response,
                                        &responseLength) &&
          responseLength >= 2) {
        const uint16_t sw =
            response[responseLength - 2] << 8 | response[responseLength - 1];
        Seen &seen = answers[sw];
        if (!seen.count++)
          memcpy(seen.apdu, apdu, sizeof(seen.apdu));
      } else {
        // The card left or stopped answering: wait for it again
        failed++;
        if (!openIsoCard(nfcModule->nfc))
          break;
      }

      if (sent % 10 == 0) {
        tft.fillRect(10, tftHeight / 2, tftWidth - 20, 40, willyConfig.bgColor);
        tft.setCursor(10, tftHeight / 2);
        tft.print("Enviados: " + String(sent) + "  Falhas: " + String(failed));
        tft.setCursor(10, tftHeight / 2 + 20);
        tft.print("Respostas diferentes: " + String(answers.size()));
      }
      delay(1);
    }
  }
  delete nfcModule;

  if (!answers.empty()) {
    String report = "Enviados: " + String(sent) + "\nFalhas: " + String(failed) +
                    "\nStatus Vezes Primeiro comando (CLA INS P1 P2)\n";
    for (const auto &[sw, seen] : answers) {
      char line[48];
      snprintf(line, sizeof(line), "%04X %lu %02X %02X %02X %02X\n", sw,
               (unsigned long)seen.count, seen.apdu[0], seen.apdu[1],
               seen.apdu[2], seen.apdu[3]);
      report += line;
    }
    const String path = TagOMatic::save_text("apdu_fuzz", ".txt", report);
    if (path.isEmpty())
      displayError("Relatorio nao foi salvo", true);
    else
      displaySuccess("Salvo em " + path, true);
  }
  returnToMenu = true;
}

void MifareDefaultKeys() { TagOMatic tool(TagOMatic::KEYS_MODE); }

// Live: {n} in the URL becomes the number of the read, and [OK] changes the
// URL without leaving.
static void emulateUrl(bool live) {
  auto ask = [](const String &current) {
    const String url = keyboard(current, NdefUrlTag::MAX_URL, "URL da tag:");
    return url == "\x1B" ? String() : url;
  };
  String url = ask("https://");
  if (url.isEmpty())
    return;

  PN532 *nfcModule = openPn532();
  if (!nfcModule)
    return;

  uint32_t reads = 0;
  auto show = [&]() {
    drawMainBorderWithTitle(live ? "Live Injection" : "Emular URL");
    padprintln(url);
    padprintln("");
    padprintln("Aproxime um celular com NFC.");
    if (live) {
      padprintln("[OK] troca a URL. {n} vira o numero da leitura.");
      padprintln("Leituras: " + String(reads));
    }
    padprintln("[ESC] para sair.");
  };
  show();

  uint8_t request[255];
  uint8_t response[NdefUrlTag::MAX_RESPONSE];
  while (!check(EscPress)) {
    if (live && check(SelPress)) {
      const String changed = ask(url);
      if (!changed.isEmpty())
        url = changed;
      show();
    }
    if (!nfcModule->nfc.TgInitAsTarget())
      continue;
    printCenterFootnote("Leitor conectado");

    String content = url;
    if (live)
      content.replace("{n}", String(++reads));
    NdefUrlTag tag(content.c_str());
    uint8_t length = sizeof(request);
    while (nfcModule->nfc.TgGetData(request, &length)) {
      nfcModule->nfc.TgSetData(response, tag.respond(request, length, response));
    }
    if (live)
      show();
    printCenterFootnote("Leitor afastado ");
  }

  delete nfcModule;
  returnToMenu = true;
}

void NDEFUrlEmulation() { emulateUrl(false); }
void NDEFLiveEmulation() { emulateUrl(true); }

// The library keeps these two private and has no command for a chosen UID nor
// for the chip status. Naming a private member is allowed in an explicit
// instantiation.
using WaitReady = bool (Adafruit_PN532::*)(uint16_t);
using ReadData = void (Adafruit_PN532::*)(uint8_t *, uint8_t);
template <WaitReady wait, ReadData read> struct PN532Access {
  friend bool pn532Command(Adafruit_PN532 &nfc, uint8_t *command, uint8_t length,
                           uint8_t *frame, uint8_t size, uint16_t timeout) {
    if (!nfc.sendCommandCheckAck(command, length, 1000) ||
        !(nfc.*wait)(timeout))
      return false;
    (nfc.*read)(frame, size);
    return frame[5] == 0xD5 && frame[6] == command[0] + 1;
  }
};
bool pn532Command(Adafruit_PN532 &, uint8_t *, uint8_t, uint8_t *, uint8_t,
                  uint16_t);
template struct PN532Access<&Adafruit_PN532::waitready,
                            &Adafruit_PN532::readdata>;

// A tag whose UID changes all the time. The PN532 always sends 08 as the first
// byte, which is the mark of a random UID in ISO 14443-3.
void RandomUidEmulation() {
  PN532 *nfcModule = openPn532();
  if (!nfcModule)
    return;

  drawMainBorderWithTitle("UID Obfuscator");
  padprintln("O UID muda a cada 5 segundos.");
  padprintln("[ESC] para sair.");

  uint8_t command[38] = {0x8C, 0x05, 0x04, 0x00, 0, 0, 0, 0x20};
  uint8_t frame[64];
  uint32_t reads = 0;
  uint32_t changed = 0;
  bool first = true;
  while (!check(EscPress)) {
    if (first || millis() - changed > 5000) {
      first = false;
      changed = millis();
      esp_fill_random(command + 4, 3);
      char text[40];
      snprintf(text, sizeof(text), "UID 08 %02X %02X %02X  Leituras %lu ",
               command[4], command[5], command[6], (unsigned long)reads);
      printCenterFootnote(text);
    }
    if (!pn532Command(nfcModule->nfc, command, sizeof(command), frame,
                      sizeof(frame), 1000))
      continue;
    reads++;
    changed = millis() - 5001; // never the same UID twice
    uint8_t length = sizeof(frame);
    uint8_t request[255];
    uint8_t notFound[] = {0x6A, 0x82};
    while (nfcModule->nfc.TgGetData(request, &length))
      nfcModule->nfc.TgSetData(notFound, sizeof(notFound));
  }

  delete nfcModule;
  returnToMenu = true;
}

// Looks for the 13.56 MHz field of an active reader, hidden ones included.
void ReaderFieldDetector() {
  PN532 *nfcModule = openPn532();
  if (!nfcModule)
    return;

  drawMainBorderWithTitle("Skimmer Hunter");
  padprintln("Passe devagar perto da maquina.");
  padprintln("Acusa qualquer leitor NFC ligado:");
  padprintln("a propria maquina e celulares tambem.");
  padprintln("Nao ve skimmer de tarja ou de chip.");
  padprintln("[ESC] para sair.");

  uint8_t frame[16];
  uint8_t fieldOff[] = {0x32, 0x01, 0x00};
  const bool ready = pn532Command(nfcModule->nfc, fieldOff, sizeof(fieldOff),
                                  frame, sizeof(frame), 1000);
  if (!ready)
    displayError("PN532 nao respondeu", true);

  int shown = -1;
  uint32_t seenAt = 0;
  bool seen = false;
  while (ready && !check(EscPress)) {
    uint8_t status[] = {0x04}; // GetGeneralStatus: error, field, targets
    if (pn532Command(nfcModule->nfc, status, sizeof(status), frame,
                     sizeof(frame), 100) &&
        frame[8] == 0x01) {
      seen = true;
      seenAt = millis();
    }
    // Readers pulse their field: hold the warning between two pulses
    const int now = seen && millis() - seenAt < 1000;
    if (now != shown) {
      shown = now;
      printCenterFootnote(now ? "LEITOR NFC DETECTADO" : "Nenhum leitor perto  ");
    }
  }

  delete nfcModule;
  returnToMenu = true;
}
