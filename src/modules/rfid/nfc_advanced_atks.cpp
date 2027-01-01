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

void NDEFUrlEmulation() {
  String url = keyboard("https://", NdefUrlTag::MAX_URL, "URL da tag:");
  if (url == "\x1B" || url.length() == 0)
    return;

  drawMainBorderWithTitle("Emular URL");
  padprintln(url);
  padprintln("");
  padprintln("Aproxime um celular com NFC.");
  padprintln("[ESC] para sair.");

  PN532 *nfcModule = openPn532();
  if (!nfcModule)
    return;

  NdefUrlTag tag(url.c_str());
  uint8_t request[255];
  uint8_t response[NdefUrlTag::MAX_RESPONSE];

  while (!check(EscPress)) {
    if (!nfcModule->nfc.TgInitAsTarget())
      continue;
    printCenterFootnote("Leitor conectado");

    uint8_t length = sizeof(request);
    while (nfcModule->nfc.TgGetData(request, &length)) {
      nfcModule->nfc.TgSetData(response, tag.respond(request, length, response));
    }
    printCenterFootnote("Leitor afastado ");
  }

  delete nfcModule;
  returnToMenu = true;
}
