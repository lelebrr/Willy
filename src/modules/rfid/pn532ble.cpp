#ifndef LITE_VERSION
#include "pn532ble.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "ndef_t4t.h"
#include "tag_dump.h"
#include "tag_layout.h"

Pn532ble::Pn532ble() { setup(); }

Pn532ble::~Pn532ble() {}

void Pn532ble::setup() {
  displayBanner();

  if (connect())
    showDeviceInfo();

  delay(500);
  return loop();
}

bool Pn532ble::connect() {
  displayInfo("Ligue o PN532 BLE");
  delay(500);
  displayBanner();
  padprintln("");
  displayInfo("Buscando...");

  if (!pn532_ble.searchForDevice()) {
    displayError("Nao encontrado");
    delay(1000);
    return false;
  }

  if (!pn532_ble.connectToDevice()) {
    displayError("Falha na conexao");
    delay(1000);
    return false;
  }
  displaySuccess("Conectado");
  delay(800);

  return true;
}

void Pn532ble::loop() {
  while (1) {
    if (check(EscPress)) {
      returnToMenu = true;
      break;
    }

    if (check(SelPress)) {
      selectMode();
    }

#ifdef HAS_KEYBOARD
    if (pn532_ble.isConnected()) {
      if (checkLetterShortcutPress() == 'h') {
        setMode(HF_14A_SCAN_MODE);
      }

      if (checkLetterShortcutPress() == 'v') {
        setMode(GET_FW_MODE);
      }

      if (checkLetterShortcutPress() == 'c') {
        setMode(HF_MF_READ_MODE);
      }

      if (checkLetterShortcutPress() == 'u') {
        setMode(HF_MFU_READ_MODE);
      }
      if (checkLetterShortcutPress() == 'e') {
        setMode(HF_TG_INIT_AS_TARGET_MODE);
      }
    }

    if (pn532_ble.isPN532Killer()) {
      if (checkLetterShortcutPress() == 'H') {
        setMode(HF_15_SCAN_MODE);
      }

      if (checkLetterShortcutPress() == 'l') {
        setMode(LF_EM4100_SCAN_MODE);
      }
      if (checkLetterShortcutPress() == 'i') {
        setMode(HF_ISO15693_READ_MODE);
      }
    }
#endif
  }
}

void Pn532ble::selectMode() {
  options = {};
  if (pn532_ble.isConnected()) {
    options.push_back({"Escanear Tag", [this]() { scanTagMenu(); }});
    options.push_back({"Ler Tag", [this]() { readTagMenu(); }});
    options.push_back({"Emular Tag", [this]() { loadNdefEmulateMenu(); }});
    if (mfd.size() > 0 || mfud.size() > 0 || iso15dump.size() > 0) {
      options.push_back({"Gravar Dump", [this]() { writeDumpMenu(); }});
      options.push_back({"Salvar Dump", [this]() { saveDumpMenu(); }});
    };
  }
  options.push_back({"Carregar Dump", [this]() { loadDumpMenu(); }});
  options.push_back({"Voltar", [this]() { setMode(STANDBY_MODE); }});

  loopOptions(options);
}

void Pn532ble::scanTagMenu() {
  options = {
      {"Scan ISO14443A", [this]() { setMode(HF_14A_SCAN_MODE); }},
  };

  if (pn532_ble.isPN532Killer()) {
    options.push_back(
        {"Scan ISO15693", [this]() { setMode(HF_15_SCAN_MODE); }});
    options.push_back(
        {"Scan EM4100", [this]() { setMode(LF_EM4100_SCAN_MODE); }});
  }

  options.push_back({"Voltar", [this]() { selectMode(); }});

  loopOptions(options);
}

void Pn532ble::readTagMenu() {
  options = {
      {"Ler MFC", [this]() { setMode(HF_MF_READ_MODE); }},
      {"Ler MFU", [this]() { setMode(HF_MFU_READ_MODE); }},
  };

  if (pn532_ble.isPN532Killer()) {
    options.push_back(
        {"Ler ISO15693", [this]() { setMode(HF_ISO15693_READ_MODE); }});
    options.push_back(
        {"Ler EM4100", [this]() { setMode(LF_EM4100_SCAN_MODE); }});
  }

  options.push_back({"Voltar", [this]() { selectMode(); }});

  loopOptions(options);
}

void Pn532ble::writeDumpMenu() {
  options = {};

  if (mfd.size() > 0) {
    options.push_back({"Gravar MFC", [this]() { setMode(HF_MF_WRITE_MODE); }});
  }

  if (mfud.size() > 0) {
    options.push_back({"Gravar MFU", [this]() { setMode(HF_MFU_WRITE_MODE); }});
  }

  if (pn532_ble.isPN532Killer() && iso15dump.size() > 0) {
    options.push_back(
        {"Gravar ISO15693", [this]() { setMode(HF_ISO15693_WRITE_MODE); }});
  }

  options.push_back({"Voltar", [this]() { selectMode(); }});

  loopOptions(options);
}

void Pn532ble::saveDumpMenu() {
  options = {};
  if (mfd.size() > 0) {
    options.push_back({"Salvar dump MFC", [this]() {
                         String fileName = saveHfDumpBinFile(
                             mfd, pn532_ble.hf14aTagInfo.uid_hex, "mf-");
                         if (fileName != "") {
                           displaySuccess("Salvo em " + fileName);
                         } else {
                           displayError("Falha ao salvar dump");
                         }
                       }});
  }

  if (mfud.size() > 0) {
    options.push_back({"Salvar dump MFU", [this]() {
                         String fileName = saveHfDumpBinFile(
                             mfud, pn532_ble.hf14aTagInfo.uid_hex, "mfu-");
                         if (fileName != "") {
                           displaySuccess("Salvo em " + fileName);
                         } else {
                           displayError("Falha ao salvar dump");
                         }
                       }});
  }

  if (iso15dump.size() > 0) {
    options.push_back({"Salvar dump ISO15693", [this]() {
                         String fileName = saveHfDumpBinFile(
                             iso15dump, pn532_ble.hf15TagInfo.uid_hex,
                             "iso15-");
                         if (fileName != "") {
                           displaySuccess("Salvo em " + fileName);
                         } else {
                           displayError("Falha ao salvar dump");
                         }
                       }});
  }

  options.push_back({"Voltar", [this]() { selectMode(); }});
  loopOptions(options);
}

void Pn532ble::loadDumpMenu() {
  options = {
      {"Carregar MFC", [this]() { setMode(HF_MF_LOAD_DUMP_MODE); }},
      {"Carregar MFU", [this]() { setMode(HF_MFU_LOAD_DUMP_MODE); }},
      {"Carregar ISO15693", [this]() { setMode(HF_ISO15693_LOAD_DUMP_MODE); }},
      {"Voltar", [this]() { selectMode(); }},
  };

  loopOptions(options);
}

void Pn532ble::loadNdefEmulateMenu() {
  String prefix = "";
  bool chosen = false;
  auto choose = [&](const char *text) {
    prefix = text;
    chosen = true;
  };

  options = {
      {"Visitar Willy", [&]() { choose("https://github.com/lelebrr/Willy"); }},
      {"Abrir Url", [&]() { choose("https://"); }},
      {"Ligacao", [&]() { choose("tel:"); }},
      {"Enviar Email", [&]() { choose("mailto:"); }},
      {"Customizado", [&]() { choose(""); }},
      {"Voltar", [&]() {}},
  };
  delay(200);
  loopOptions(options);
  if (!chosen)
    return setMode(STANDBY_MODE);

  String ndef_data = keyboard(prefix, NdefUrlTag::MAX_URL, "URL da tag:");
  ndef_data.trim();
  if (ndef_data.isEmpty() || ndef_data == "\x1B")
    return setMode(STANDBY_MODE);
  emulationNdefData = ndef_data;
  setMode(HF_TG_INIT_AS_TARGET_MODE);
}

void Pn532ble::setMode(AppMode mode) {
  currentMode = mode;

  displayBanner();
  switch (mode) {
  case STANDBY_MODE:
    padprintln("");
    padprintln("[ok] - Selecionar modo");
#ifdef HAS_KEYBOARD
    if (pn532_ble.isConnected()) {
      padprintln("[h] - Scan ISO14443A");
    }
    if (pn532_ble.isPN532Killer()) {
      padprintln("[H] - Scan ISO15693");
      padprintln("[l] - Scan EM4100");
    }
    padprintln("");
    if (pn532_ble.isConnected()) {
      padprintln("[c] - Ler Mifare Classic");
      padprintln("[u] - Ler Mifare Ultralight");
    }
    if (pn532_ble.isPN532Killer()) {
      padprintln("[i] - Ler ISO15693");
    }
#endif
    break;
  case GET_FW_MODE:
    if (pn532_ble.isConnected()) {
      showDeviceInfo();
    } else {
      padprintln("Dispositivo nao conectado");
    }
    break;
  case HF_14A_SCAN_MODE:
    hf14aScan();
    break;
  case HF_15_SCAN_MODE:
    hf15Scan();
    break;
  case LF_EM4100_SCAN_MODE:
    lfScan();
    break;
  case HF_MF_READ_MODE:
    hf14aMfReadDumpMode();
    break;
  case HF_MFU_READ_MODE:
    hf14aMfuReadDumpMode();
    break;
  case HF_ISO15693_READ_MODE:
    hf15ReadDumpMode();
    break;
  case HF_MF_WRITE_MODE:
    hf14aMfWriteDumpMode();
    break;
  case HF_MFU_WRITE_MODE:
    hf14aMfuWriteDumpMode();
    break;
  case HF_ISO15693_WRITE_MODE:
    hf15WriteDumpMode();
    break;
  case HF_MF_LOAD_DUMP_MODE:
    loadMifareClassicDumpFile();
    break;
  case HF_MFU_LOAD_DUMP_MODE:
    loadMifareUltralightDumpFile();
    break;
  case HF_ISO15693_LOAD_DUMP_MODE:
    loadIso15693DumpFile();
    break;
  case HF_TG_INIT_AS_TARGET_MODE:
    ntagEmulationMode();
    break;
  }
}

void Pn532ble::displayBanner() {
  drawMainBorderWithTitle("PN532 BLE");
  padprintln("Modo PN532 HSU em BLE");
  delay(100);
}

void Pn532ble::showDeviceInfo() {
  displayBanner();
  padprintln("Dispositivo: " + String(pn532_ble.getName().c_str()));
  pn532_ble.setNormalMode();
  bool res = pn532_ble.getVersion();
  if (!res) {
    displayError("Falha ao obter versao");
    delay(1000);
    return;
  }
  uint8_t *version = pn532_ble.cmdResponse.data;
  uint8_t dataSize = pn532_ble.cmdResponse.dataSize;
  String versionStr = "Versao: ";
  for (size_t i = 0; i < (size_t)dataSize; i++) {
    versionStr += version[i] < 0x10 ? " 0" : " ";
    versionStr += String(version[i], HEX);
  }
  padprintln(versionStr);
  padprintln("------------");
  padprintln("");
  padprintln("[ok] - Selecionar modo");
}

void Pn532ble::hf14aScan() {
  displayBanner();
  padprintln("HF 14a Scan");
  delay(200);
  pn532_ble.setNormalMode();
  PN532_BLE::Iso14aTagInfo tagInfo = pn532_ble.hf14aScan();
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
  } else if (tagInfo.uid.size() != 4 && tagInfo.uid.size() != 7 &&
             tagInfo.uid.size() != 10) {
    displayError("Nao eh Tag ISO14443A");
  } else {
    padprintln("------------");
    padprintln("Tipo: " + tagInfo.type);
    padprintln("UID:  " + tagInfo.uid_hex);
    padprintln("ATQA: " + tagInfo.atqa_hex);
    padprintln("SAK:  " + tagInfo.sak_hex);
    if (tagInfo.sak == 0x00) {
      padprintln("------------");
    } else if (tagInfo.sak == 0x08 || tagInfo.sak == 0x09 ||
               tagInfo.sak == 0x18) {
      bool isGen1A = pn532_ble.isGen1A();
      padprintln("Gen1A: " + String(isGen1A ? "Sim" : "Nao"));
      bool isGen3 = pn532_ble.isGen3();
      padprintln("Gen3:  " + String(isGen3 ? "Sim" : "Nao"));
      bool isGen4 = pn532_ble.isGen4(gen4pwd);
      padprintln("Gen4:  " + String(isGen4 ? "Sim" : "Nao"));
    }
  }
}

void Pn532ble::hf15Scan() {
  displayBanner();
  padprintln("HF 15 Scan");
  delay(200);
  if (!pn532_ble.isPN532Killer()) {
    displayError("Nao suportado");
    return;
  }
  pn532_ble.setNormalMode();
  PN532_BLE::Iso15TagInfo tagInfo = pn532_ble.hf15Scan();
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
  } else if (tagInfo.uid.size() != 8) {
    displayError("Nao eh Tag ISO15693");
  } else {
    padprintln("------------");
    padprintln("UID:  " + tagInfo.uid_hex);
    tagInfo = pn532_ble.hf15Info();
    padprintln("DSFID: " + String(tagInfo.dsfid, HEX));
    padprintln("AFI:   " + String(tagInfo.afi, HEX));
    padprintln("ICRef: " + String(tagInfo.icRef, HEX));
    padprintln("Blocos: " + String(tagInfo.blockSize));
  }
}

void Pn532ble::lfScan() {
  displayBanner();
  padprintln("LF Scan");
  delay(200);
  if (!pn532_ble.isPN532Killer()) {
    displayError("Nao suportado");
    return;
  }

  pn532_ble.setNormalMode();
  PN532_BLE::LfTagInfo tagInfo = pn532_ble.lfScan();
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
  } else {
    padprintln("------------");
    padprintln("UID: " + tagInfo.uid_hex);
    // The number printed on the card: the 4 bytes after the version
    const uint32_t id = (uint32_t)tagInfo.uid[1] << 24 | tagInfo.uid[2] << 16 |
                        tagInfo.uid[3] << 8 | tagInfo.uid[4];
    padprintln("ID:  " + String(id));
  }
}

void updateArea(ScrollableTextArea &area) {
  if (check(PrevPagePress)) {
    area.scrollUp();
  } else if (check(NextPagePress)) {
    area.scrollDown();
  }
  area.draw();
}

// Shows a new line at the bottom of the area
static void logLine(ScrollableTextArea &area, const String &text) {
  area.addLine(text);
  area.scrollDown();
  area.draw();
}

// Keeps the result on screen, with scrolling, until [OK] or [ESC]
static void waitClose(ScrollableTextArea &area) {
  logLine(area, "------------");
  while (check(SelPress)) {
    updateArea(area);
    yield();
  }
  while (!check(SelPress) && !check(EscPress)) {
    updateArea(area);
    yield();
  }
}

static String bytesToHex(const uint8_t *data, size_t size) {
  String text;
  char hex[3];
  for (size_t i = 0; i < size; i++) {
    snprintf(hex, sizeof(hex), "%02X", data[i]);
    text += hex;
  }
  return text;
}

static std::vector<uint8_t> hexToBytes(const std::string &hex) {
  std::vector<uint8_t> bytes;
  for (size_t i = 0; i + 1 < hex.size(); i += 2)
    bytes.push_back(strtoul(hex.substr(i, 2).c_str(), NULL, 16));
  return bytes;
}

// The library gives back the previous answer when a command fails, so the
// answer is cleared first. `response` is status + data (+ CRC when raw).
bool Pn532ble::readBlock(uint8_t block, uint8_t *data) {
  pn532_ble.cmdResponse.dataSize = 0;
  const std::vector<uint8_t> response = pn532_ble.mfRdbl(block);
  if (response.size() < 17 || response[0] != 0x00)
    return false;
  memcpy(data, response.data() + 1, 16);
  return true;
}

bool Pn532ble::sendRaw(const std::vector<uint8_t> &command, uint8_t *data) {
  pn532_ble.cmdResponse.dataSize = 0;
  const std::vector<uint8_t> response = pn532_ble.sendData(command, true);
  if (response.empty() || response[0] != 0x00 || (data && response.size() < 17))
    return false;
  if (data)
    memcpy(data, response.data() + 1, 16);
  return true;
}

// Opens the sector of `block` with a known key, left in pn532_ble.mifareKey
bool Pn532ble::openSector(uint8_t block, bool useKeyA) {
  auto opens = [&](const uint8_t *key) {
    pn532_ble.hf14aScan(); // a refused key halts the card
    if (pn532_ble.hf14aTagInfo.uid.size() < 4)
      return false;
    memmove(pn532_ble.mifareKey, key, 6);
    pn532_ble.cmdResponse.dataSize = 0;
    return pn532_ble.mfAuth(pn532_ble.hf14aTagInfo.uid, block,
                            pn532_ble.mifareKey, useKeyA);
  };
  if (opens(pn532_ble.mifareKey)) // usually the same in every sector
    return true;
  for (const auto &key : known_mifare_keys())
    if (opens(key.data()))
      return true;
  return false;
}

void Pn532ble::hf14aMfReadDumpMode() {
  displayBanner();
  padprintln("HF MFC Dump");
  padprintln("------------");
  pn532_ble.setNormalMode();
  PN532_BLE::Iso14aTagInfo tagInfo = pn532_ble.hf14aScan();
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
    return;
  }
  const int sectorCount = TagLayout::classicSectors(tagInfo.sak);
  if (!sectorCount) {
    displayError("Nao e MIFARE Classic");
    return;
  }
  mfd.clear();
  drawMainBorder(true);
  ScrollableTextArea area(FP, 10, 28, tftWidth - 20, tftHeight - 38);

  const int blocks = TagLayout::firstBlock(sectorCount);
  const bool gen1A = pn532_ble.isGen1A();
  const bool gen4 = !gen1A && pn532_ble.isGen4(gen4pwd);
  logLine(area, "TIPO: " + tagInfo.type);
  logLine(area, "UID:  " + tagInfo.uid_hex);
  if (gen1A || gen4)
    logLine(area, gen1A ? "MAGI: Gen1A" : "MAGI: Gen4");
  logLine(area, "------------");

  bool complete = true;
  const std::vector<uint8_t> pwd = hexToBytes(gen4pwd);
  auto addBlock = [&](int block, const uint8_t *data) {
    mfd.insert(mfd.end(), data, data + 16);
    logLine(area, String(block) + " " + bytesToHex(data, 16));
  };

  if (gen1A || gen4) { // magic cards answer without keys
    for (int block = 0; block < blocks && complete; block++) {
      uint8_t data[16];
      std::vector<uint8_t> command = {0x30, (uint8_t)block};
      if (gen4)
        command = {0xCF, pwd[0], pwd[1], pwd[2], pwd[3], 0xCE, (uint8_t)block};
      complete = sendRaw(command, data);
      if (complete)
        addBlock(block, data);
      else
        logLine(area, "Bloco " + String(block) + " leitura falhou");
    }
  } else {
    for (int s = 0; s < sectorCount; s++) {
      const int first = TagLayout::firstBlock(s);
      const int trailer = first + TagLayout::sectorSize(s) - 1;

      // Key B first: key A stays open for the reading
      uint8_t keyB[6];
      const bool hasB = openSector(first, false);
      if (hasB)
        memcpy(keyB, pn532_ble.mifareKey, 6);
      bool useKeyA = true;
      if (!openSector(first, true)) {
        useKeyA = false;
        if (!hasB || !openSector(first, false)) {
          logLine(area, "Setor " + String(s) + ": nenhuma chave conhecida");
          complete = false;
          continue;
        }
      }

      for (int block = first; block <= trailer; block++) {
        uint8_t data[16];
        if (!readBlock(block, data)) {
          logLine(area, "Bloco " + String(block) + " leitura falhou");
          complete = false;
          break; // the card halted
        }
        if (block == trailer) { // the card hides its keys
          if (useKeyA)
            memcpy(data, pn532_ble.mifareKey, 6);
          else
            logLine(area, "Setor " + String(s) + ": chave A desconhecida");
          if (hasB)
            memcpy(data + 10, keyB, 6);
          else if (!TagLayout::keyBReadable(data))
            logLine(area, "Setor " + String(s) + ": chave B desconhecida");
        }
        addBlock(block, data);
      }
    }
  }

  // The .bin file has no block numbers, so it only makes sense when complete
  if (!complete) {
    mfd.clear();
    logLine(area, "Copia incompleta: nao da para salvar");
  }
  pn532_ble.wakeup();
  waitClose(area);
}

// Reads every page the tag has. Each read returns 4 pages and the last one
// goes around to page 0, so the real end is searched in the last group.
std::vector<uint8_t> Pn532ble::readUltralight() {
  std::vector<uint8_t> dump;
  uint8_t data[16];
  int page = 0;
  while (page < 256 && readBlock(page, data)) {
    dump.insert(dump.end(), data, data + 16);
    page += 4;
  }
  pn532_ble.hf14aScan(); // a refused read halts the tag
  if (page == 0)
    return dump;
  for (int last = page - 3; last < page && last < 256; last++) {
    if (!readBlock(last, data)) {
      dump.resize(last * 4);
      pn532_ble.hf14aScan();
      break;
    }
  }
  return dump;
}

void Pn532ble::hf14aMfuReadDumpMode() {
  displayBanner();
  padprintln("HF MFU Dump");
  padprintln("------------");
  pn532_ble.setNormalMode();
  PN532_BLE::Iso14aTagInfo tagInfo = pn532_ble.hf14aScan();
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
    return;
  }
  if (tagInfo.sak != 0x00) {
    displayError("Nao e Ultralight nem NTAG");
    return;
  }
  drawMainBorder(true);
  ScrollableTextArea area(FP, 10, 28, tftWidth - 20, tftHeight - 38);

  mfud = readUltralight();
  const int pages = mfud.size() / 4;
  const char *name = TagLayout::ultralightName(pages);
  logLine(area, "TIPO: " + String(name ? name : tagInfo.type.c_str()));
  logLine(area, "UID:  " + tagInfo.uid_hex);
  logLine(area, "PAGINAS: " + String(pages));
  if (!name)
    logLine(area, "Tamanho incomum: pode ter area com senha");
  logLine(area, "------------");

  for (int page = 0; page < pages; page++) {
    const uint8_t *data = mfud.data() + page * 4;
    String line = (page < 10 ? "0" : "") + String(page) + " " +
                  bytesToHex(data, 4) + "  |  ";
    for (int k = 0; page > 2 && k < 4; k++)
      line += data[k] >= 32 && data[k] <= 126 ? (char)data[k] : ' ';
    logLine(area, line);
  }
  if (pages > 16) {
    const std::string ndef =
        TagLayout::ndefText(mfud.data() + 16, mfud.size() - 16);
    if (!ndef.empty())
      logLine(area, ndef.c_str());
  }

  pn532_ble.wakeup();
  waitClose(area);
}

void Pn532ble::hf14aMfuWriteDumpMode() {
  displayBanner();
  padprintln("HF MFU Gravar Dump");
  pn532_ble.setNormalMode();
  PN532_BLE::Iso14aTagInfo tagInfo = pn532_ble.hf14aScan();
  padprintln("------------");
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
    return;
  }
  if (tagInfo.sak != 0x00) {
    displayError("Nao e Ultralight nem NTAG");
    return;
  }

  auto userEnd = [](const std::vector<uint8_t> &dump) {
    return dump.size() < 16 ? 0
                            : TagLayout::userEnd(dump.size() / 4, &dump[12]);
  };
  const int end = userEnd(mfud);
  if (end > userEnd(readUltralight())) {
    displayError("O dump nao cabe nesta tag");
    return;
  }

  drawMainBorder(true);
  ScrollableTextArea area(FP, 10, 28, tftWidth - 20, tftHeight - 38);
  logLine(area, "UID:  " + tagInfo.uid_hex);
  logLine(area, "------------");
  // UID, lock bits, configuration and password are never written
  for (int page = 4; page < end; page++) {
    const std::vector<uint8_t> data(mfud.begin() + page * 4,
                                    mfud.begin() + page * 4 + 4);
    uint8_t check[16];
    pn532_ble.cmdResponse.dataSize = 0;
    if (!pn532_ble.mfuWrbl(page, data) || !readBlock(page, check) ||
        memcmp(check, data.data(), 4) != 0) {
      logLine(area, "Pagina " + String(page) + " grava. falhou");
      pn532_ble.hf14aScan();
      continue;
    }
    logLine(area, "Pagina " + String(page) + " gravada");
  }

  pn532_ble.wakeup();
  waitClose(area);
}

void Pn532ble::hf14aMfWriteDumpMode() {
  displayBanner();
  padprintln("HF 14A Gravar Dump");
  pn532_ble.setNormalMode();
  PN532_BLE::Iso14aTagInfo tagInfo = pn532_ble.hf14aScan();
  padprintln("------------");
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
    return;
  }
  drawMainBorder(true);
  ScrollableTextArea area(FP, 10, 28, tftWidth - 20, tftHeight - 38);
  logLine(area, "UID:  " + tagInfo.uid_hex);
  logLine(area, "Tipo: " + tagInfo.type);

  const int blocks = mfd.size() / 16;
  auto block = [&](int i) {
    return std::vector<uint8_t>(mfd.begin() + i * 16, mfd.begin() + i * 16 + 16);
  };
  auto report = [&](int i, bool success) {
    logLine(area, "Bloco " + String(i) +
                      (success ? " gravado" : " grava. falhou"));
  };

  if (mfd.size() == 1024 && pn532_ble.isGen1A()) {
    logLine(area, "Gravar na Gen1A");
    logLine(area, "------------");
    for (int i = 0; i < blocks; i++)
      report(i, sendRaw({0xA0, (uint8_t)i}) && sendRaw(block(i)));
  } else if (pn532_ble.isGen4(gen4pwd)) {
    logLine(area, "Gravar na Gen4");
    logLine(area, "------------");
    const bool shortUid = tagInfo.uidSize == 4;
    const std::vector<uint8_t> *config = nullptr;
    String gen4Type = shortUid ? "4B " : "7B ";
    if (mfd.size() == 320) {
      config = shortUid ? &default4bS20Config : &default7bS20Config;
      gen4Type += "S20";
    } else if (mfd.size() == 1024) {
      config = shortUid ? &default4bS50Config : &default7bS50Config;
      gen4Type += "S50";
    } else {
      config = shortUid ? &default4bS70Config : &default7bS70Config;
      gen4Type += "S70";
    }

    std::vector<uint8_t> prefix = {0xCF};
    const std::vector<uint8_t> pwd = hexToBytes(gen4pwd);
    prefix.insert(prefix.end(), pwd.begin(), pwd.end());
    std::vector<uint8_t> command = prefix;
    command.push_back(0xF0);
    command.insert(command.end(), config->begin(), config->end());
    if (sendRaw(command)) {
      logLine(area, "Config Gen4 para " + gen4Type + " sucesso");
      delay(500);
      for (int i = 0; i < blocks; i++) {
        command = prefix;
        command.push_back(0xCD);
        command.push_back(i);
        const std::vector<uint8_t> data = block(i);
        command.insert(command.end(), data.begin(), data.end());
        report(i, sendRaw(command));
      }
    } else {
      logLine(area, "Config Gen4 para " + gen4Type + " falhou");
    }
  } else if (pn532_ble.isGen3()) {
    logLine(area, "Gravar na Gen3");
    logLine(area, "------------");
    std::vector<uint8_t> command = {0x90, 0xFB, 0xCC, 0xCC, 0x07};
    command.insert(command.end(), mfd.begin(), mfd.begin() + tagInfo.uidSize);
    sendRaw(command);
    command = {0x90, 0xF0, 0xCC, 0xCC, 0x10};
    command.insert(command.end(), mfd.begin(), mfd.begin() + 16);
    const bool success = sendRaw(command);
    logLine(area, success ? "UID e bloco 0 gravados"
                          : "UID e bloco 0: gravacao falhou");
    if (success)
      hf14aMfWriteDump(area);
  } else {
    hf14aMfWriteDump(area);
  }
  pn532_ble.wakeup();
  waitClose(area);
}

// Ordinary card: block 0 is read-only and a wrong trailer would lock the
// sector for good, so only the data blocks are written
void Pn532ble::hf14aMfWriteDump(ScrollableTextArea &area) {
  const int blocks = mfd.size() / 16;
  for (int s = 0; TagLayout::firstBlock(s) < blocks; s++) {
    const int first = TagLayout::firstBlock(s);
    // Key B is often the only one allowed to write
    bool useKeyA = false;
    if (!openSector(first, false)) {
      useKeyA = true;
      if (!openSector(first, true)) {
        logLine(area, "Setor " + String(s) + ": nenhuma chave conhecida");
        continue;
      }
    }
    for (int block = first; !TagLayout::isTrailer(block); block++) {
      if (block == 0)
        continue;
      const std::vector<uint8_t> data(mfd.begin() + block * 16,
                                      mfd.begin() + block * 16 + 16);
      pn532_ble.cmdResponse.dataSize = 0;
      bool success = pn532_ble.mfWrbl(block, data);
      if (!success && !useKeyA) { // the card may want key A for writing
        useKeyA = openSector(first, true);
        pn532_ble.cmdResponse.dataSize = 0;
        success = useKeyA && pn532_ble.mfWrbl(block, data);
      }
      logLine(area, "Bloco " + String(block) +
                        (success ? " gravado" : " grava. falhou"));
      if (!success && !openSector(first, useKeyA))
        break;
    }
  }
}

static void logIso15Info(ScrollableTextArea &area,
                         const PN532_BLE::Iso15TagInfo &tagInfo) {
  area.addLine("UID:  " + tagInfo.uid_hex);
  area.addLine("DSFID: " + String(tagInfo.dsfid, HEX));
  area.addLine("AFI:   " + String(tagInfo.afi, HEX));
  area.addLine("ICRef: " + String(tagInfo.icRef, HEX));
  area.addLine("Blocos: " + String(tagInfo.blockSize));
  logLine(area, "------------");
}

void Pn532ble::hf15ReadDumpMode() {
  displayBanner();
  padprintln("HF 15 Dump");
  pn532_ble.setNormalMode();
  PN532_BLE::Iso15TagInfo tagInfo = pn532_ble.hf15Scan();
  padprintln("------------");
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
    return;
  }
  tagInfo = pn532_ble.hf15Info();
  if (tagInfo.blockSize == 0) {
    displayError("A tag nao informou o tamanho");
    return;
  }

  ScrollableTextArea area(FP, 10, 28, tftWidth - 20, tftHeight - 38);
  logIso15Info(area, tagInfo);
  iso15dump.clear();
  for (int i = 0; i < tagInfo.blockSize; i++) {
    pn532_ble.cmdResponse.dataSize = 0;
    const std::vector<uint8_t> res = pn532_ble.hf15Rdbl(i);
    if (res.size() < 5 || res[0] != 0x00) {
      iso15dump.clear();
      logLine(area, "Bloco " + String(i) + " leitura falhou");
      logLine(area, "Copia incompleta: nao da para salvar");
      break;
    }
    iso15dump.insert(iso15dump.end(), res.begin() + 1, res.begin() + 5);
    logLine(area, String(i) + " " + bytesToHex(res.data() + 1, 4));
  }
  waitClose(area);
}

void Pn532ble::hf15WriteDumpMode() {
  displayBanner();
  padprintln("HF 15 Gravar Dump");
  pn532_ble.setNormalMode();
  PN532_BLE::Iso15TagInfo tagInfo = pn532_ble.hf15Scan();
  padprintln("------------");
  if (tagInfo.uid.empty()) {
    displayError("Nenhuma tag encontrada");
    return;
  }
  tagInfo = pn532_ble.hf15Info();
  const size_t blocks = iso15dump.size() / 4;
  if (blocks > tagInfo.blockSize) {
    displayError("O dump nao cabe nesta tag");
    return;
  }

  ScrollableTextArea area(FP, 10, 28, tftWidth - 20, tftHeight - 38);
  logIso15Info(area, tagInfo);
  for (size_t i = 0; i < blocks; i++) {
    const std::vector<uint8_t> data(iso15dump.begin() + i * 4,
                                    iso15dump.begin() + i * 4 + 4);
    pn532_ble.cmdResponse.dataSize = 0;
    logLine(area, "Bloco " + String(i) +
                      (pn532_ble.hf15Wrbl(i, data) ? " gravado"
                                                   : " grava. falhou"));
  }
  waitClose(area);
}

// Loads a .bin chosen by the user into `dump` and shows it in lines of `unit`
// bytes. Keeps the previous dump when the file is not valid.
void Pn532ble::loadDumpFile(std::vector<uint8_t> &dump, size_t unit,
                            bool (*validSize)(size_t)) {
  FS *fs;
  if (!getFsStorage(fs)) {
    displayError("Sem armazenamento", true);
    return;
  }
  if (!(*fs).exists("/WillyRFID"))
    (*fs).mkdir("/WillyRFID");
  const String filePath = loopSD(*fs, true, "bin", "/WillyRFID");
  if (filePath == "")
    return;

  File file = (*fs).open(filePath, FILE_READ);
  if (!file) {
    displayError("Erro ao abrir arquivo", true);
    return;
  }
  const size_t size = file.size();
  if (!validSize(size)) {
    displayError("Tamanho invalido: " + String(size), true);
    return;
  }
  std::vector<uint8_t> data(size);
  if (file.read(data.data(), size) != size) {
    displayError("Erro ao ler arquivo", true);
    return;
  }
  file.close();
  dump = data;

  displayBanner();
  ScrollableTextArea area(FP, 10, 28, tftWidth - 20, tftHeight - 38);
  area.addLine("Dump: " + filePath);
  area.addLine("Tamanho: " + String(size));
  logLine(area, "------------");
  for (size_t i = 0; i < size; i += unit)
    logLine(area, String(i / unit) + " " + bytesToHex(&dump[i], unit));
  waitClose(area);
}

void Pn532ble::loadMifareClassicDumpFile() {
  loadDumpFile(mfd, 16, [](size_t size) {
    return size == 320 || size == 1024 || size == 2048 || size == 4096;
  });
}

void Pn532ble::loadMifareUltralightDumpFile() {
  loadDumpFile(mfud, 4, [](size_t size) {
    return size >= 64 && size <= 1024 && size % 4 == 0;
  });
}

void Pn532ble::loadIso15693DumpFile() {
  loadDumpFile(iso15dump, 4, [](size_t size) {
    return size > 0 && size <= 1024 && size % 4 == 0;
  });
}

void Pn532ble::ntagEmulationMode() {
  ScrollableTextArea area(FP, 10, 28, tftWidth - 20, tftHeight - 38);
  area.addLine("Emular Tag");
  area.addLine(emulationNdefData);
  logLine(area, "------------");

  const std::vector<uint8_t> tgInitAsTargetCmd = {
      0x04, 0x08, 0x00, 0x11, 0x22, 0x33, 0x60, 0x01, 0xFE, 0xA2,
      0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xC0, 0xC1, 0xC2, 0xC3, 0xC4,
      0xC5, 0xC6, 0xC7, 0xFF, 0xFF, 0xAA, 0x99, 0x88, 0x77, 0x66,
      0x55, 0x44, 0x33, 0x22, 0x11, 0x00, 0x00};
  if (pn532_ble.tgInitAsTarget(tgInitAsTargetCmd).empty()) {
    displayError("Falha ao iniciar emulacao", true);
    return;
  }
  logLine(area, "Aproxime um celular com NFC");

  NdefUrlTag tag(emulationNdefData.c_str());
  uint8_t response[NdefUrlTag::MAX_RESPONSE];
  while (!check(SelPress) && !check(EscPress)) {
    updateArea(area);

    pn532_ble.cmdResponse.dataSize = 0;
    const std::vector<uint8_t> request = pn532_ble.getData();
    if (request.empty()) {
      pn532_ble.inRelease();
      delay(10);
      continue;
    }
    if (request[0] == 0x29 || request[0] == 0x25) {
      logLine(area, "Leitor afastado");
      pn532_ble.tgInitAsTarget(tgInitAsTargetCmd);
      continue;
    }
    if (request.size() < 2) {
      delay(10);
      continue;
    }

    // The first byte is the status of the PN532, the rest is the APDU
    const size_t length =
        tag.respond(request.data() + 1, request.size() - 1, response);
    logLine(area, "<= " + bytesToHex(request.data() + 1, request.size() - 1));
    pn532_ble.setData(std::vector<uint8_t>(response, response + length));
    logLine(area, "=> " + bytesToHex(response, length));
  }

  pn532_ble.setNormalMode();
}

String Pn532ble::saveHfDumpBinFile(const std::vector<uint8_t> &data, String uid,
                                   String prefix) {
  FS *fs;
  if (!getFsStorage(fs))
    return "";
  // Same folder that the "Carregar Dump" menu opens
  if (!(*fs).exists("/WillyRFID"))
    (*fs).mkdir("/WillyRFID");
  uid.replace(" ", "");
  const String base = "/WillyRFID/" + prefix + uid;
  String filePath = base + ".bin";
  for (int i = 1; (*fs).exists(filePath); i++)
    filePath = base + "_" + String(i) + ".bin";

  File file = (*fs).open(filePath, FILE_WRITE);
  if (!file)
    return "";
  const bool complete = file.write(data.data(), data.size()) == data.size();
  file.close();
  return complete ? filePath : String();
}
#endif
