#include "nfc_advanced_atks.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/settings.h"
#include "modules/rfid/PN532.h"
#include "modules/rfid/ndef_t4t.h"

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
  module->nfc.SAMConfig();
  return module;
}

void APDUCommandFuzzer() {
  drawMainBorderWithTitle("APDU Fuzzer");
  printSubtitle("Aguardando Cartao ISO...");
  padprintln("Pressione [ESC] para cancelar.");

  PN532 *nfcModule = openPn532();
  if (!nfcModule)
    return;

  uint8_t uid[7];
  uint8_t uidLength;
  bool found = false;

  // Wait for card
  while (1) {
    if (check(EscPress)) {
      delete nfcModule;
      returnToMenu = true;
      return;
    }
    if (nfcModule->nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid,
                                           &uidLength, 200)) {
      found = true;
      break;
    }
  }

  if (found) {
    printCenterFootnote("Fuzzing Iniciado!");
    uint32_t fuzzedCount = 0;

    while (1) {
      if (check(EscPress))
        break;

      // Generate randomized APDU command
      // Format: CLA, INS, P1, P2, Lc, Data..., Le
      uint8_t apdu[255];
      uint8_t apduLen = 5 + (esp_random() % 20); // Random length

      apdu[0] = esp_random() % 256; // CLA
      apdu[1] = esp_random() % 256; // INS
      apdu[2] = esp_random() % 256; // P1
      apdu[3] = esp_random() % 256; // P2
      apdu[4] = apduLen - 5;        // Lc

      for (int i = 5; i < apduLen; i++) {
        apdu[i] = esp_random() % 256; // Fuzzed payload
      }

      uint8_t response[255];
      uint8_t responseLength = 255;

      // Send to card
      nfcModule->nfc.inDataExchange(apdu, apduLen, response, &responseLength);
      fuzzedCount++;

      // Update UI
      if (fuzzedCount % 10 == 0) {
        tft.fillRect(10, tftHeight / 2 + 20, tftWidth - 20, 20,
                     willyConfig.bgColor);
        tft.setCursor(10, tftHeight / 2 + 20);
        tft.print("APDUs Enviados: ");
        tft.print(fuzzedCount);
      }
      delay(10);
    }
  }

  delete nfcModule;
  returnToMenu = true;
}

void MifareDefaultKeys() {
  drawMainBorderWithTitle("Chaves Padrao");
  padprintln("Aproxime um cartao MIFARE Classic");
  padprintln("[ESC] para sair.");

  PN532 *nfcModule = openPn532();
  if (!nfcModule)
    return;

  uint8_t keys[][6] = {{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},
                       {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5},
                       {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7},
                       {0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5},
                       {0x4D, 0x3A, 0x99, 0xC3, 0x51, 0xDD},
                       {0x1A, 0x98, 0x2C, 0x7E, 0x45, 0x9A},
                       {0x71, 0x4C, 0x5C, 0x88, 0x6E, 0x97},
                       {0xA0, 0xB0, 0xC0, 0xD0, 0xE0, 0xF0},
                       {0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};
  uint8_t uid[7];
  uint8_t uidLength;
  String found;

  while (!check(EscPress)) {
    if (!nfcModule->nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid,
                                            &uidLength, 200))
      continue;

    for (auto &key : keys) {
      // A failed authentication halts the card: select it again for each key
      if (!nfcModule->nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid,
                                              &uidLength, 500))
        break;
      if (nfcModule->nfc.mifareclassic_AuthenticateBlock(uid, uidLength, 4, 0,
                                                         key)) {
        char hex[13];
        snprintf(hex, sizeof(hex), "%02X%02X%02X%02X%02X%02X", key[0], key[1],
                 key[2], key[3], key[4], key[5]);
        found = hex;
        break;
      }
    }
    if (found.length())
      displaySuccess("Setor 1, chave A: " + found, true);
    else
      displayInfo("Nenhuma chave padrao abriu", true);
    break;
  }

  delete nfcModule;
  returnToMenu = true;
}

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
