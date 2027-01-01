#ifndef LITE_VERSION
#include "emv_reader.hpp"
#include "BerTlv.h"
#include "core/display.h"
#include <globals.h>

void EMVReader::setup() {
  _cancelled = false;
  switch (willyConfigPins.rfidModule) {
  case PN532_I2C_MODULE:
    _rfid = new PN532(PN532::CONNECTION_TYPE::I2C);
    break;
#ifdef M5STICK
  case PN532_I2C_SPI_MODULE:
    _rfid = new PN532(PN532::CONNECTION_TYPE::I2C_SPI);
    break;
#endif
  case PN532_SPI_MODULE:
    _rfid = new PN532(PN532::CONNECTION_TYPE::SPI);
    break;
  default: {
    displayError("Precisa do modulo PN532", true);
    return;
  }
  }

  if (!_rfid->begin()) {
    displayError("PN532 nao encontrado", true);
    return;
  }
  nfc = &(_rfid->nfc);

  displayInfo("Aguardando cartao EMV...");
  EMVCard card = read_emv_card();
  if (_cancelled)
    return;
  display_emv(card);
  card.free_resources();
}

static uint8_t *copy_bytes(const uint8_t *data, size_t size) {
  uint8_t *copy = (uint8_t *)malloc(size);
  if (copy)
    memcpy(copy, data, size);
  return copy;
}

void EMVReader::parse_pan(std::vector<uint8_t> *afl_content, EMVCard *card) {
  const size_t pos = std::find(afl_content->begin(), afl_content->end(), 0x5A) -
                     afl_content->begin();
  if (pos + 1 >= afl_content->size())
    return;
  const size_t len = afl_content->at(pos + 1);
  if (len == 0 || len > 10 || pos + 2 + len > afl_content->size())
    return;
  card->pan = copy_bytes(afl_content->data() + pos + 2, len);
  card->pan_len = card->pan ? len : 0;
}

// Finds 5F <tag> SIZE YEAR MONTH and returns MONTH/YEAR, the order printed on
// the card. Null when the record does not have it.
static uint8_t *find_date(const std::vector<uint8_t> &content, uint8_t tag) {
  for (size_t i = 0; i + 4 < content.size(); i++) {
    if (content[i] == 0x5F && content[i + 1] == tag) {
      const uint8_t date[] = {content[i + 4], content[i + 3]};
      return copy_bytes(date, sizeof(date));
    }
  }
  return nullptr;
}

std::vector<uint8_t> EMVReader::emv_ask_for_aid() {
  uint8_t uid[10];
  uint8_t len;
  uint8_t response[240];
  uint8_t response_len = 0;
  std::vector<uint8_t> aid;
  while (!_cancelled) {
    if (check(EscPress)) {
      _cancelled = true;
      break;
    }

    // Short timeout allows us to poll for EscPress while waiting for a card
    if (nfc->readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &len, 100)) {
      /* Select Application */
      uint8_t ask_for_aid_apdu[] = {0x00, 0xA4, 0x04, 0x00, 0x0e, 0x32, 0x50,
                                    0x41, 0x59, 0x2e, 0x53, 0x59, 0x53, 0x2e,
                                    0x44, 0x44, 0x46, 0x30, 0x31, 0x00};
      if (nfc->EMVinDataExchange(ask_for_aid_apdu, sizeof(ask_for_aid_apdu),
                                 response, &response_len)) {
        std::vector<uint8_t> response_vector(&response[0],
                                             &response[response_len]);
        BerTlv Tlv;
        Tlv.SetTlv(response_vector);
        if (Tlv.GetValue("4F", &aid) != OK) { // Application ID
          Serial.println("Can't get AID");
          aid.clear();
        }
        Serial.println("Success AID");
      }
      break;
    }

    delay(50);
  }
  return aid;
}

std::vector<uint8_t> EMVReader::emv_ask_for_app_name() {
  uint8_t response[240];
  uint8_t response_len = 0;
  std::vector<uint8_t> app_name;
  uint8_t ask_for_aid_apdu[] = {0x00, 0xA4, 0x04, 0x00, 0x0e, 0x32, 0x50,
                                0x41, 0x59, 0x2e, 0x53, 0x59, 0x53, 0x2e,
                                0x44, 0x44, 0x46, 0x30, 0x31, 0x00};
  if (nfc->EMVinDataExchange(ask_for_aid_apdu, sizeof(ask_for_aid_apdu),
                             response, &response_len)) {
    std::vector<uint8_t> response_vector(&response[0], &response[response_len]);
    BerTlv Tlv;
    Tlv.SetTlv(response_vector);
    if (Tlv.GetValue("50", &app_name) != OK) { // Card name
      Serial.println("Can't get app name");
      app_name.clear();
    }
    Serial.println("Success app_name");
  }
  return app_name;
}

std::vector<uint8_t> EMVReader::emv_ask_for_pdol(std::vector<uint8_t> *aid) {
  uint8_t response[240];
  uint8_t response_len = 0;
  std::vector<uint8_t> pdol;
  /* ------------------- AID -----------------*/
  uint8_t ask_for_pdol[] = {0x00, 0xa4, 0x04, 0x00, 0x07, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x90, 0x00};
  memcpy(ask_for_pdol + 5, aid->data(), std::min<size_t>(aid->size(), 7));

  if (nfc->EMVinDataExchange(ask_for_pdol, sizeof(ask_for_pdol), response,
                             &response_len)) {
    std::vector<uint8_t> response_vector(&response[0], &response[response_len]);

    BerTlv Tlv;
    Tlv.SetTlv(response_vector);
    if (Tlv.GetValue("9F38", &pdol) != OK) { // PDOL(Some card doesn't have it)
      Serial.println("Can't get PDOL");
      pdol.clear();
    }
  }
  return pdol;
}

void EMVReader::emv_read_visa(std::vector<uint8_t> *pdol_data, EMVCard *card) {
  uint8_t response[240];
  uint8_t response_len = 0;

  uint8_t payload[] = {
      // --- HEADER ---
      0x80, 0xA8, 0x00,
      0x00, // CLA, INS, P1, P2

      0x23, // Len: 35 bytes (0x23 Hex)

      // --- DATA FIELD ---
      0x83,
      0x21, // Payload len

      // Payload
      0x20, 0x00, 0x00,
      0x00, // 9F66 (TTQ - Visa Standard)
      0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, // 9F02 (Amount 0)
      0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, // 9F03 (Amount Other 0)
      0x03,
      0x80, // 9F1A (Country: Italy)
      0x00, 0x00, 0x00, 0x00,
      0x00, // 95   (TVR: No errors)
      0x09,
      0x78, // 5F2A (Currency: Euro)
      0x25, 0x11,
      0x25, // 9A   (Date: 25 Nov 25)
      0x00, // 9C   (Tx Type: Purchase)
      0x12, 0x34, 0x56,
      0x78, // 9F37 (Unpredictable Num)

      0x00 // Len of response expected by the card(0 means all)
  };

  if (nfc->EMVinDataExchange(payload, sizeof(payload), response,
                             &response_len)) {
    std::vector<uint8_t> response_vector(&response[0], &response[response_len]);

    BerTlv Tlv;
    Tlv.SetTlv(response_vector);
    std::vector<uint8_t> container;
    if (Tlv.GetValue("57", &container) != OK || container.size() < 11) {
      Serial.println("Can't get Track 2 Equivalent Data(PAN for VISA)");
    } else {
      Serial.println("PAN found in Track 2 Equivalent Data");
      card->pan = copy_bytes(container.data(), 8);
      card->pan_len = card->pan ? 8 : 0;

      // Index 8 is separator 'D' and first digit of ValidTo month
      // Index 9 is second digit of ValidTo month and first digit of ValidTo
      // year Index 10 is second digit of ValidTo year and first digit of
      // Service Code
      const uint8_t validto[] = {
          (uint8_t)(container[9] << 4 | container[10] >> 4),
          (uint8_t)(container[8] << 4 | container[9] >> 4)};
      card->validto = copy_bytes(validto, sizeof(validto));
    }
  }
}

std::vector<uint8_t> EMVReader::emv_get_processing_options_no_pdol() {
  uint8_t response[240];
  uint8_t response_len = 0;
  std::vector<uint8_t> afl;
  uint8_t ask_for_afl[] = {0x80, 0xa8, 0x00, 0x00,
                           0x02, 0x83, 0x00, 0x00}; // Get AFL

  if (nfc->EMVinDataExchange(ask_for_afl, sizeof(ask_for_afl), response,
                             &response_len)) {
    std::vector<uint8_t> response_vector(&response[0], &response[response_len]);
    BerTlv Tlv;
    Tlv.SetTlv(response_vector);
    if (Tlv.GetValue("94", &afl) != OK) { // AFL
      Serial.println("Can't get AFL");
      afl.clear();
    }
  }
  return afl;
}

std::vector<uint8_t> EMVReader::emv_read_record(uint8_t p1, uint8_t p2) {
  uint8_t response[240];
  uint8_t response_len = 0;
  std::vector<uint8_t> result;

  uint8_t read_afl[] = {0x00, 0xB2, p1, p2, 0x00};

  if (nfc->EMVinDataExchange(read_afl, sizeof(read_afl), response,
                             &response_len)) {
    result = std::vector<uint8_t>(&response[0], &response[response_len]);
  }
  return result;
}

void EMVReader::read_afl(EMVCard *card, std::vector<uint8_t> *afl) {
  for (size_t i = 0; i + 1 < afl->size() && !card->pan; i += 4) {
    const uint8_t sfi = afl->at(i) >> 3; // Get SFI from AFL entry
    const uint8_t record_start = afl->at(i + 1);

    std::vector<uint8_t> afl_content =
        emv_read_record(record_start, (sfi << 3) | 0b00000100);
    if (afl_content.empty())
      continue;

    BerTlv Tlv;
    Tlv.SetTlv(afl_content);
    std::vector<uint8_t> container;
    if (Tlv.GetValue("5A", &container) == OK && !container.empty()) {
      card->pan = copy_bytes(container.data(), container.size());
      card->pan_len = card->pan ? container.size() : 0;
    } else {
      // The TLV is often corrupted with the PN532: look for the tag itself
      parse_pan(&afl_content, card);
    }
    if (card->pan) {
      card->validfrom = find_date(afl_content, 0x25);
      card->validto = find_date(afl_content, 0x24);
    }
  }
}

bool is_visa(EMVCard *card) {
  for (size_t i = 0; i < AID_DICT_SIZE; i++) {
    if (memcmp(card->aid, known_aid[i].aid, 7) == 0) {
      if (known_aid[i].vendor == EMV_VISA)
        return true;
      else
        return false;
    }
  }

  return false;
}

EMVCard EMVReader::read_emv_card() {
  EMVCard res;
  if (_cancelled)
    return res;

  std::vector<uint8_t> aid = emv_ask_for_aid(); // Perform Application Selection
  if (_cancelled)
    return res;

  if (aid.empty()) { // If we can't get AID, we can't read the card
    res.parsed = false;
    Serial.println("Can't read card");
  } else {
    // Copy AID to result card
    aid.resize(7); // the size compared with the known ones
    res.aid = copy_bytes(aid.data(), aid.size());

    // Initialize Application Process
    std::vector<uint8_t> pdol =
        emv_ask_for_pdol(&aid); // Check if card require PDOL(for example, VISA)

    if (pdol.empty()) { // No PDOL(for example Mastercard)
      std::vector<uint8_t> afl =
          emv_get_processing_options_no_pdol(); // Try to get AFL without PDOL

      if (!afl.empty()) {
        // Read Application data
        read_afl(&res, &afl); // Read AFL
      } else {
        Serial.println("Nao foi possivel obter AFL");
      }
    } else {
      if (is_visa(&res)) {
        Serial.println("VISA card detected");
        emv_read_visa(&pdol, &res);

      } else {
        Serial.println(
            "Cartao nao-VISA com PDOL detectado, ainda nao suportado");
      }
    }
  }

  Serial.println("EMV Read complete");
  return res;
}

// From https://github.com/huckor/BER-TLV
std::string BinToAscii(uint8_t *BinData, size_t size)

{
  char AsciiHexNo[5];
  std::string Return;
  for (size_t i = 0; i < size; i++) {
    sprintf(AsciiHexNo, "%02X", BinData[i]);
    Return += AsciiHexNo;
  }

  return Return;
}

void EMVReader::display_emv(EMVCard card) {
  drawMainBorderWithTitle("Ler Cartao EMV");
  std::string aid;
  std::string pan;
  std::string issuedate;
  std::string validto;

  if (card.parsed) {
    bool found = false;
    for (size_t i = 0; i < AID_DICT_SIZE && !found; i++) {
      if (memcmp(card.aid, known_aid[i].aid, 7) == 0) {
        found = true;
        aid = known_aid[i].name;
        padprintln(known_aid[i].name);
        break;
      }
    }

    if (!found) {
      padprintln("Fornecedor cartao desconh.");
    }
    if (card.pan != nullptr) {
      pan = BinToAscii(card.pan, card.pan_len);
      // Add some spacing
      size_t pad = 0;
      for (size_t i = 0; i < pan.size(); i++) {
        if (i % 4 == 0 && i != 0) {
          pan.insert(pan.begin() + i + (pad++), ' ');
        }
      }

      padprintln(pan.c_str());
    } else {
      padprintln("PAN Desconhecido");
    }
    if (card.validfrom != nullptr) {
      issuedate = BinToAscii(card.validfrom, 2);
      issuedate.insert(issuedate.begin() + 2, '/');
      padprintln(issuedate.c_str());
    } else {
      padprintln("Data de emissao desconhecida");
    }

    if (card.validto != nullptr) {
      validto = BinToAscii(card.validto, 2);
      validto.insert(validto.begin() + 2, '/');
      padprintln(validto.c_str());
    } else {
      padprintln("Data de validade desconhecida");
    }
  } else {
    padprintln("Falha ao ler Cartao EMV.");
  }

  padprintln("Pressione qualquer tecla...");

  while (!AnyKeyPress) {
    delay(100);
  }

  options = {};
  options.emplace_back("Salvar", [this, aid, pan, issuedate, validto]() {
    this->save_emv(aid.c_str(), pan.c_str(), issuedate.c_str(),
                   validto.c_str());
  });
  options.emplace_back("Sair", [this]() { return; });

  loopOptions(options);
}

void EMVReader::save_emv(const char *aid, const char *pan,
                         const char *validfrom, const char *validto) {
  FS *fs;
  if (!getFsStorage(fs))
    return;

  if (!(*fs).exists("/WillyRFID"))
    (*fs).mkdir("/WillyRFID");
  if (!(*fs).exists("/WillyRFID/Scans"))
    (*fs).mkdir("/WillyRFID/Scans");

  String filename = "emv_";
  String pan_dashed = String(pan);
  pan_dashed.replace(" ", "_");
  filename += pan_dashed;
  filename += ".txt";

  File file = (*fs).open("/WillyRFID/Scans/" + filename, FILE_WRITE);

  if (!file) {
    displayError("Erro ao abrir arquivo.");
    return;
  }

  file.println("Fornecedor: " + String(aid));
  file.println("Numero Cartao Credito: " + String(pan));
  file.println("Valido De: " + String(validfrom));
  file.println("Valido Ateh: " + String(validto));

  file.close();
  displaySuccess("Dados EMV salvos.");
}
#endif
