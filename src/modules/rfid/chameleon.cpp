/**
 * @file chameleon.cpp
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Emulate tags using a Chameleon device
 * @version 0.1
 * @date 2024-10-09
 */

#include "chameleon.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/type_convertion.h"
#include "globals.h"
#include "tag_dump.h"
#include "tag_layout.h"

Chameleon::Chameleon() { setup(); }

Chameleon::~Chameleon() {
  if (_scanned_set.size() > 0) {
    saveScanResult();
    _scanned_set.clear();
    _scanned_tags.clear();
  }
}

void Chameleon::setup() {
  displayBanner();

  if (!connect())
    return;

  displayBanner();

  setMode(BATTERY_INFO_MODE);
  vTaskDelay(pdMS_TO_TICKS(500));
  return loop();
}

bool Chameleon::connect() {
  displayInfo("Ligue o dispositivo Chameleon", true);

  displayBanner();
  padprintln("");
  padprintln("Buscando Dispositivo Chameleon...");

  if (!chmUltra.searchChameleonDevice()) {
    displayError("Chameleon nao encontrado", true);
    return false;
  }

  if (!chmUltra.connectToChamelon()) {
    displayError("Erro conexao Chameleon", true);
    return false;
  }

  displaySuccess("Chameleon Conectado");
  delayWithReturn(1000);

  return true;
}

void Chameleon::loop() {
  while (1) {
    if (check(EscPress) || returnToMenu) {
      break;
    }

    if (check(SelPress)) {
      selectMode();
    }

    switch (currentMode) {
    case BATTERY_INFO_MODE:
      getBatteryInfo();
      break;

    case FACTORY_RESET_MODE:
      factoryReset();
      break;

    case CHANGE_SLOT_MODE:
      changeActiveSlot();
      break;

    case CYCLE_SLOTS_MODE:
      cycleSlots();
      break;

    case FULL_SCAN_MODE:
      fullScanTags();
      break;

    case LF_READ_MODE:
      readLFTag();
      break;
    case LF_SCAN_MODE:
      scanLFTags();
      break;
    case LF_CLONE_MODE:
      cloneLFTag();
      break;
    case LF_CUSTOM_UID_MODE:
      customLFUid();
      break;
    case LF_EMULATION_MODE:
      emulateLF();
      break;
    case LF_SAVE_MODE:
      saveFileLF();
      break;
    case LF_LOAD_MODE:
      loadFileLF();
      break;

    case HF_READ_MODE:
      readHFTag();
      break;
    case HF_SCAN_MODE:
      scanHFTags();
      break;
    case HF_WRITE_MODE:
      writeHFData();
      break;
    case HF_CLONE_MODE:
      cloneHFTag();
      break;
    case HF_CUSTOM_UID_MODE:
      customHFUid();
      break;
    case HF_EMULATION_MODE:
      emulateHF();
      break;
    case HF_SAVE_MODE:
      saveFileHF();
      break;
    case HF_LOAD_MODE:
      loadFileHF();
      break;
    }
  }
}

void Chameleon::addOptionSetMode(const char *name, AppMode mode) {
  options.push_back({name, [this, mode]() { setMode(mode); }});
}

void Chameleon::selectMode() {
  options = {};

  if (_hf_read_uid) {
    addOptionSetMode("HF Clonar UID", HF_CLONE_MODE);
    addOptionSetMode("HF Gravar dados", HF_WRITE_MODE);
    addOptionSetMode("HF Emulacao", HF_EMULATION_MODE);
    addOptionSetMode("HF Salvar arquivo", HF_SAVE_MODE);
  }
  addOptionSetMode("HF Ler", HF_READ_MODE);
  addOptionSetMode("HF Scan", HF_SCAN_MODE);
  addOptionSetMode("HF Carregar arq.", HF_LOAD_MODE);
  addOptionSetMode("HF UID Custom.", HF_CUSTOM_UID_MODE);

  if (_lf_read_uid) {
    addOptionSetMode("LF Clonar UID", LF_CLONE_MODE);
    addOptionSetMode("LF Emulacao", LF_EMULATION_MODE);
    addOptionSetMode("LF Salvar arquivo", LF_SAVE_MODE);
  }
  addOptionSetMode("LF Ler", LF_READ_MODE);
  addOptionSetMode("LF Scan", LF_SCAN_MODE);
  addOptionSetMode("LF Carregar arq.", LF_LOAD_MODE);
  addOptionSetMode("LF UID Custom.", LF_CUSTOM_UID_MODE);

  addOptionSetMode("Scan Completo", FULL_SCAN_MODE);
  addOptionSetMode("Trocar Slot Ativo", CHANGE_SLOT_MODE);
  addOptionSetMode("Ciclo de Slots", CYCLE_SLOTS_MODE);
  addOptionSetMode("Reset de Fabrica", FACTORY_RESET_MODE);

  loopOptions(options);
  options.clear();
}

void Chameleon::setMode(AppMode mode) {
  currentMode = mode;
  _battery_set = false;

  displayBanner();

  if (_scanned_set.size() > 0) {
    saveScanResult();
    _scanned_set.clear();
    _scanned_tags.clear();
  }

  chmUltra.cmdChangeMode(chmUltra.HW_MODE_READER);

  switch (mode) {
  case LF_READ_MODE:
  case HF_READ_MODE:
    _lf_read_uid = false;
    _hf_read_uid = false;
    break;
  case LF_SCAN_MODE:
  case HF_SCAN_MODE:
  case FULL_SCAN_MODE:
    _scanned_set.clear();
    _scanned_tags.clear();
    break;
  case LF_LOAD_MODE:
  case HF_LOAD_MODE:
  case LF_CUSTOM_UID_MODE:
  case HF_CUSTOM_UID_MODE:
    _lf_read_uid = false;
    _hf_read_uid = false;
    break;
  case LF_CLONE_MODE:
    padprintln("Novo UID: " + printableLFUID);
    padprintln("");
    break;
  case HF_CLONE_MODE:
    padprintln("Tipo Disp.: " + printableHFUID.piccType);
    padprintln("Novo UID: " + printableHFUID.uid);
    padprintln("");
    break;
  case LF_EMULATION_MODE:
    padprintln("UID: " + printableLFUID);
    padprintln("");
    break;
  case HF_EMULATION_MODE:
    padprintln("Tipo Disp.: " + printableHFUID.piccType);
    padprintln("UID: " + printableHFUID.uid);
    padprintln("");
    break;

  case HF_WRITE_MODE:
    padprintln("Aproxime a tag que vai receber:");
    padprintln(String(dataPages) + " blocos de dados");
    padprintln("");
    break;

  case CHANGE_SLOT_MODE:
  case CYCLE_SLOTS_MODE:
  case LF_SAVE_MODE:
  case HF_SAVE_MODE:
  case BATTERY_INFO_MODE:
  case FACTORY_RESET_MODE:
    break;
  }
  delayWithReturn(300);
}

void Chameleon::displayBanner() {
  drawMainBorderWithTitle("CHAMELEON");

  switch (currentMode) {
  case CHANGE_SLOT_MODE:
  case CYCLE_SLOTS_MODE:
    printSubtitle("TROCAR SLOT");
    break;
  case BATTERY_INFO_MODE:
    printSubtitle("INFO BATERIA");
    break;
  case FACTORY_RESET_MODE:
    printSubtitle("RESET FABRICA");
    break;
  case FULL_SCAN_MODE:
    printSubtitle("SCAN COMPLETO");
    break;

  case LF_READ_MODE:
    printSubtitle("LF MODO LEITURA");
    break;
  case LF_SCAN_MODE:
    printSubtitle("LF MODO SCAN");
    break;
  case LF_CLONE_MODE:
    printSubtitle("LF MODO CLONE");
    break;
  case LF_CUSTOM_UID_MODE:
    printSubtitle("LF UID CUSTOM.");
    break;
  case LF_EMULATION_MODE:
    printSubtitle("LF MODO EMULACAO");
    break;
  case LF_SAVE_MODE:
    printSubtitle("LF MODO SALVAR");
    break;
  case LF_LOAD_MODE:
    printSubtitle("LF MODO CARREGAR");
    break;

  case HF_READ_MODE:
    printSubtitle("HF MODO LEITURA");
    break;
  case HF_SCAN_MODE:
    printSubtitle("HF MODO SCAN");
    break;
  case HF_CLONE_MODE:
    printSubtitle("HF MODO CLONE");
    break;
  case HF_WRITE_MODE:
    printSubtitle("HF MODO GRAVAR");
    break;
  case HF_CUSTOM_UID_MODE:
    printSubtitle("HF UID CUSTOM.");
    break;
  case HF_EMULATION_MODE:
    printSubtitle("HF MODO EMULACAO");
    break;
  case HF_SAVE_MODE:
    printSubtitle("HF MODO SALVAR");
    break;
  case HF_LOAD_MODE:
    printSubtitle("HF MODO CARREGAR");
    break;
  }

  tft.setTextSize(FP);
  padprintln("");
  padprintln("Pressione [OK] para mudar modo.");
  padprintln("");
}

void Chameleon::dumpHFCardDetails() {
  padprintln("Tipo Disp.: " + printableHFUID.piccType);
  padprintln("UID: " + printableHFUID.uid);
  padprintln("ATQA: " + printableHFUID.atqa);
  padprintln("SAK: " + printableHFUID.sak);
  padprintln("Lidos: " + String(dataPages) + "/" + String(totalPages));
  if (!pageReadSuccess)
    padprintln("[!] Falha ao ler blocos de dados");
}

void Chameleon::dumpScanResults() {
  for (int i = (int)_scanned_tags.size(); i > 0; i--) {
    if (_scanned_tags.size() > 5 && (size_t)i <= _scanned_tags.size() - 5)
      return;
    padprintln(String(i) + ": " + _scanned_tags[i - 1].tagType + " | " +
               _scanned_tags[i - 1].uid);
  }
}

uint8_t Chameleon::selectSlot() {
  uint8_t slot = 0; // none chosen
  options = {
      {"1", [&]() { slot = 1; }}, {"2", [&]() { slot = 2; }},
      {"3", [&]() { slot = 3; }}, {"4", [&]() { slot = 4; }},
      {"5", [&]() { slot = 5; }}, {"6", [&]() { slot = 6; }},
      {"7", [&]() { slot = 7; }}, {"8", [&]() { slot = 8; }},
  };
  loopOptions(options, MENU_TYPE_SUBMENU, "Definir Slot Emulacao");

  return slot;
}

bool Chameleon::isMifareClassic(byte sak) {
  return TagLayout::classicSectors(sak) > 0;
}

// HW Methods

void Chameleon::getBatteryInfo() {
  if (_battery_set)
    return;

  const bool success =
      chmUltra.cmdBatteryInfo() && chmUltra.cmdResponse.dataSize >= 3;

  displayBanner();
  padprintln("");
  padprintln(success
                 ? "Bateria " + String(chmUltra.cmdResponse.data[2]) + "%"
                 : String("Bateria: sem resposta"));

  _battery_set = true;

  vTaskDelay(pdMS_TO_TICKS(200));
}

void Chameleon::changeActiveSlot() {
  uint8_t slot = selectSlot();
  if (!slot)
    return setMode(BATTERY_INFO_MODE);

  displayBanner();

  if (chmUltra.cmdChangeActiveSlot(slot) &&
      chmUltra.cmdChangeMode(chmUltra.HW_MODE_EMULATOR)) {
    displaySuccess("Slot " + String(slot) + " ativo");
    delayWithReturn(1000);
  } else {
    displayError("Erro ao trocar de slot.", true);
  }

  setMode(BATTERY_INFO_MODE);
}

void Chameleon::factoryReset() {
  bool proceed = false;

  options = {
      {"Nao", [&]() { proceed = false; }},
      {"Sim", [&]() { proceed = true; }},
  };
  loopOptions(options, MENU_TYPE_SUBMENU, "Proceder com Reset Fabrica?");

  displayBanner();

  if (!proceed) {
    displayInfo("Abortando reset fabrica.");
    delayWithReturn(500);
  } else if (chmUltra.cmdFactoryReset()) {
    displaySuccess("Reset fabrica sucesso");
    delayWithReturn(500);
  } else {
    displayError("Erro reset fabrica", true);
  }

  delayWithReturn(500);
  returnToMenu = true;
}

// LF Methods

void Chameleon::readLFTag() {
  if (millis() - _lastReadTime < 2000)
    return;

  if (!chmUltra.cmdLFRead())
    return;

  formatLFUID();
  lfTagData = chmUltra.lfTagData;

  displayBanner();
  padprintln("UID: " + printableLFUID);

  _lf_read_uid = true;
  _lastReadTime = millis();
  delayWithReturn(500);
}

void Chameleon::scanLFTags() {
  if (!chmUltra.cmdLFRead())
    return;

  formatLFUID();

  if (_scanned_set.find(printableLFUID) == _scanned_set.end()) {
    Serial.println("Nova tag LF: " + printableLFUID);
    _scanned_set.insert(printableLFUID);
    _scanned_tags.push_back({"LF", printableLFUID});
  }

  displayBanner();
  dumpScanResults();

  delayWithReturn(200);
}

void Chameleon::cloneLFTag() {
  if (!chmUltra.cmdLFRead())
    return;

  if (chmUltra.cmdLFWrite(lfTagData.uidByte, lfTagData.size)) {
    displaySuccess("UID gravado com sucesso.");
    delayWithReturn(500);
  } else {
    displayError("Erro ao gravar UID na tag.", true);
  }
  delayWithReturn(500);
  setMode(BATTERY_INFO_MODE);
}

void Chameleon::customLFUid() {
  const String custom_uid = hex_keyboard("", 10, "UID (hex):");

  displayBanner();

  printableLFUID = custom_uid;
  if (!parseLFUID()) {
    if (custom_uid != "\x1B")
      displayError("UID Invalido", true);
    return setMode(BATTERY_INFO_MODE);
  }
  _lf_read_uid = true;

  options = {
      {"Clonar UID", [this]() { setMode(LF_CLONE_MODE); }},
      {"Emular", [this]() { setMode(LF_EMULATION_MODE); }},
  };
  loopOptions(options);
}

// Presents the 8 slots one after the other, until [ESC]
void Chameleon::cycleSlots() {
  padprintln("3 segundos em cada slot. [ESC] para parar.");
  bool ok = chmUltra.cmdChangeMode(chmUltra.HW_MODE_EMULATOR);
  bool stop = false;
  for (int slot = 1; ok && !stop; slot = slot % 8 + 1) {
    ok = chmUltra.cmdChangeActiveSlot(slot);
    printCenterFootnote("Slot ativo: " + String(slot));
    for (int i = 0; ok && !stop && i < 60; i++) {
      stop = check(EscPress);
      delay(50);
    }
  }
  if (!ok)
    displayError("Erro ao trocar de slot.", true);
  setMode(BATTERY_INFO_MODE);
}

void Chameleon::emulateLF() {
  uint8_t slot = selectSlot();
  if (!slot)
    return setMode(BATTERY_INFO_MODE);

  displayBanner();

  if (chmUltra.cmdEnableSlot(slot, chmUltra.RFID_LF) &&
      chmUltra.cmdChangeActiveSlot(slot) &&
      chmUltra.cmdLFEconfig(lfTagData.uidByte, lfTagData.size) &&
      chmUltra.cmdChangeMode(chmUltra.HW_MODE_EMULATOR)) {
    displaySuccess("Emulacao com sucesso.");
    delayWithReturn(1000);
  } else {
    displayError("Erro ao emular tag LF.", true);
  }

  setMode(BATTERY_INFO_MODE);
}

void Chameleon::loadFileLF() {
  displayBanner();

  if (readFileLF()) {
    displaySuccess("Arquivo carregado");
    delayWithReturn(1000);
    _lf_read_uid = true;

    options = {
        {"Clonar UID", [this]() { setMode(LF_CLONE_MODE); }},
        {"Emular", [this]() { setMode(LF_EMULATION_MODE); }},
    };
    loopOptions(options);
  } else {
    displayError("Erro ao carregar arquivo", true);
    setMode(BATTERY_INFO_MODE);
  }
}

void Chameleon::saveFileLF() {
  String data = printableLFUID;
  data.replace(" ", "");
  String filename = keyboard(data, 30, "Nome do arquivo:");
  if (filename == "\x1B" || filename.isEmpty())
    return setMode(BATTERY_INFO_MODE);

  displayBanner();

  if (writeFileLF(filename)) {
    displaySuccess("Arquivo salvo.");
    delayWithReturn(1000);
  } else {
    displayError("Erro ao gravar arquivo.", true);
  }
  setMode(BATTERY_INFO_MODE);
}

bool Chameleon::readFileLF() {
  String filepath;
  File file;
  FS *fs;

  if (!getFsStorage(fs))
    return false;
  if (!(*fs).exists("/WillyRFID"))
    (*fs).mkdir("/WillyRFID");
  filepath = loopSD(*fs, true, "RFIDLF", "/WillyRFID");
  file = fs->open(filepath, FILE_READ);

  if (!file) {
    return false;
  }

  String line;
  String strData;
  printableLFUID = "";

  while (file.available()) {
    line = file.readStringUntil('\n');
    strData = line.substring(line.indexOf(":") + 1);
    strData.trim();
    if (line.startsWith("UID:"))
      printableLFUID = strData;
  }

  file.close();
  vTaskDelay(pdMS_TO_TICKS(100));
  return parseLFUID();
}

bool Chameleon::writeFileLF(String filename) {
  FS *fs;
  if (!getFsStorage(fs))
    return false;

  if (!(*fs).exists("/WillyRFID"))
    (*fs).mkdir("/WillyRFID");
  if ((*fs).exists("/WillyRFID/" + filename + ".rfidlf")) {
    int i = 1;
    filename += "_";
    while ((*fs).exists("/WillyRFID/" + filename + String(i) + ".rfidlf"))
      i++;
    filename += String(i);
  }
  File file = (*fs).open("/WillyRFID/" + filename + ".rfidlf", FILE_WRITE);

  if (!file) {
    return false;
  }

  file.println("Filetype: Willy RFID 125kHz File");
  file.println("Version 1");
  file.println("UID: " + printableLFUID);

  file.close();
  vTaskDelay(pdMS_TO_TICKS(100));
  return true;
}

void Chameleon::formatLFUID() {
  printableLFUID =
      hexToStr(chmUltra.lfTagData.uidByte, chmUltra.lfTagData.size);
}

// EM410x only: the one the Chameleon emulates and writes has 5 bytes
bool Chameleon::parseLFUID() {
  if (parse_hex(printableLFUID, lfTagData.uidByte,
                sizeof(lfTagData.uidByte)) != 5)
    return false;
  lfTagData.size = 5;
  printableLFUID = hexToStr(lfTagData.uidByte, lfTagData.size);
  return true;
}

// HF Methods

void Chameleon::readHFTag() {
  if (millis() - _lastReadTime < 2000)
    return;

  if (!chmUltra.cmd14aScan())
    return;

  displayInfo("Lendo blocos de dados...");
  chmUltra.tagVersion.size = 0; // the version of the previous tag
  if (chmUltra.hfTagData.sak == 0x00)
    chmUltra.cmdMfuVersion();

  pageReadSuccess = readHFDataBlocks();

  formatHFData();
  hfTagData = chmUltra.hfTagData;

  displayBanner();
  dumpHFCardDetails();

  _hf_read_uid = true;
  _lastReadTime = millis();
  delayWithReturn(500);
}

void Chameleon::scanHFTags() {
  if (!chmUltra.cmd14aScan())
    return;

  formatHFData();

  if (_scanned_set.find(printableHFUID.uid) == _scanned_set.end()) {
    Serial.println("Nova tag HF: " + printableHFUID.uid);
    _scanned_set.insert(printableHFUID.uid);
    _scanned_tags.push_back({"HF", printableHFUID.uid});
  }

  displayBanner();
  dumpScanResults();

  delayWithReturn(200);
}

void Chameleon::cloneHFTag() {
  if (!isMifareClassic(hfTagData.sak) || hfTagData.size != 4) {
    displayError("So clona MIFARE Classic com UID de 4 bytes", true);
    return setMode(BATTERY_INFO_MODE);
  }

  if (!chmUltra.cmd14aScan())
    return;

  if (chmUltra.hfTagData.sak != hfTagData.sak) {
    displayError("Tipos de tag nao conferem.", true);
    return;
  }

  if (!findKey(0)) {
    displayError("Nenhuma chave conhecida abriu a tag", true);
  } else if (chmUltra.cmdMfSetUid(hfTagData.uidByte, hfTagData.size)) {
    displaySuccess("UID gravado com sucesso.");
    delayWithReturn(1000);
  } else {
    displayError("Erro ao gravar UID na tag.", true);
  }

  setMode(BATTERY_INFO_MODE);
}

void Chameleon::writeHFData() {
  if (!chmUltra.cmd14aScan())
    return;

  if (chmUltra.hfTagData.sak != hfTagData.sak) {
    displayError("Tipos de tag nao conferem.", true);
    return;
  }

  if (writeHFDataBlocks()) {
    displaySuccess("Tag gravada com sucesso.");
    delayWithReturn(1000);
  } else {
    displayError("Erro ao gravar dados na tag.", true);
  }

  setMode(BATTERY_INFO_MODE);
}

void Chameleon::customHFUid() {
  const String custom_uid = hex_keyboard("", 14, "UID (hex):");

  displayBanner();

  const bool shortUid = custom_uid.length() == 8;
  printableHFUID.uid = custom_uid;
  printableHFUID.sak = shortUid ? "08" : "00";
  printableHFUID.atqa = shortUid ? "0004" : "0044";
  // Only the UID: the data of the previous tag does not belong to it
  strAllPages = "";
  dataPages = 0;
  totalPages = 0;
  pageReadSuccess = true;
  if (!parseHFData()) {
    if (custom_uid != "\x1B")
      displayError("UID Invalido", true);
    return setMode(BATTERY_INFO_MODE);
  }
  chmUltra.tagVersion.size = 0;
  printableHFUID.piccType = chmUltra.getTagTypeStr(hfTagData.sak);
  _hf_read_uid = true;

  options = {
      {"Clonar UID", [this]() { setMode(HF_CLONE_MODE); }},
      {"Emular", [this]() { setMode(HF_EMULATION_MODE); }},
  };
  loopOptions(options);
}

void Chameleon::emulateHF() {
  if (!isMifareClassic(hfTagData.sak)) {
    displayError("Nao implementado para este tipo de tag", true);
    return setMode(BATTERY_INFO_MODE);
  }

  // The dump is uploaded in order from block 0: what could not be read goes as
  // an empty block with the factory trailer, so the rest stays in its place
  const int blocks = TagLayout::firstBlock(
      TagLayout::classicSectors(hfTagData.sak));
  String strDump = "";
  if (!strAllPages.isEmpty()) {
    strDump.reserve(blocks * 32);
    int next = 0;
    auto fill = [&](int until) {
      for (; next < until; next++)
        strDump += TagLayout::isTrailer(next)
                       ? "FFFFFFFFFFFFFF078069FFFFFFFFFFFF"
                       : "00000000000000000000000000000000";
    };
    for_each_page(strAllPages, [&](int page, byte *data, int size) {
      if (size != 16 || page < next || page >= blocks)
        return true;
      fill(page);
      for (int i = 0; i < 16; i++) {
        char hex[3];
        snprintf(hex, sizeof(hex), "%02X", data[i]);
        strDump += hex;
      }
      next++;
      return true;
    });
    fill(blocks);
  }

  uint8_t slot = selectSlot();

  ChameleonUltra::TagType tagType = chmUltra.getTagType(hfTagData.sak);

  displayBanner();

  if (chmUltra.cmdEnableSlot(slot, chmUltra.RFID_HF) &&
      chmUltra.cmdChangeActiveSlot(slot) &&
      chmUltra.cmdChangeSlotType(slot, tagType) &&
      chmUltra.cmdMfEload(strDump) &&
      chmUltra.cmdMfEconfig(hfTagData.uidByte, hfTagData.size,
                            hfTagData.atqaByte, hfTagData.sak) &&
      chmUltra.cmdChangeMode(chmUltra.HW_MODE_EMULATOR)) {
    displaySuccess(pageReadSuccess ? "Emulacao com sucesso."
                                   : "Emulando: copia incompleta");
    delayWithReturn(1000);
  } else {
    displayError("Erro ao emular tag HF.", true);
  }

  setMode(BATTERY_INFO_MODE);
}

void Chameleon::loadFileHF() {
  displayBanner();

  if (readFileHF()) {
    displaySuccess("Arquivo carregado");
    delayWithReturn(1000);
    _hf_read_uid = true;

    options = {
        {"Clonar UID", [this]() { setMode(HF_CLONE_MODE); }},
        {"Gravar Dados", [this]() { setMode(HF_WRITE_MODE); }},
        {"Emular", [this]() { setMode(HF_EMULATION_MODE); }},
    };
    loopOptions(options);
  } else {
    displayError("Erro ao carregar arquivo", true);
    setMode(BATTERY_INFO_MODE);
  }
}

void Chameleon::saveFileHF() {
  String uid_str = printableHFUID.uid;
  uid_str.replace(" ", "");
  String filename = keyboard(uid_str, 30, "Nome do arquivo:");
  if (filename == "\x1B" || filename.isEmpty())
    return setMode(BATTERY_INFO_MODE);

  displayBanner();

  if (writeFileHF(filename)) {
    displaySuccess("Arquivo salvo.");
    delayWithReturn(1000);
  } else {
    displayError("Erro ao gravar arquivo.", true);
  }

  setMode(BATTERY_INFO_MODE);
}

bool Chameleon::readFileHF() {
  String filepath;
  File file;
  FS *fs;

  if (!getFsStorage(fs))
    return false;
  if (!(*fs).exists("/WillyRFID"))
    (*fs).mkdir("/WillyRFID");
  filepath = loopSD(*fs, true, "RFID|NFC", "/WillyRFID");
  file = fs->open(filepath, FILE_READ);

  if (!file) {
    return false;
  }

  String line;
  String strData;
  printableHFUID = {};
  strAllPages = "";
  dataPages = 0;
  totalPages = 0;
  pageReadSuccess = true;

  while (file.available()) {
    line = file.readStringUntil('\n');
    strData = line.substring(line.indexOf(":") + 1);
    strData.trim();
    if (line.startsWith("Device type:"))
      printableHFUID.piccType = strData;
    if (line.startsWith("UID:"))
      printableHFUID.uid = strData;
    if (line.startsWith("SAK:"))
      printableHFUID.sak = strData;
    if (line.startsWith("ATQA:"))
      printableHFUID.atqa = strData;
    if (line.startsWith("Pages total:"))
      totalPages = strData.toInt();
    if (line.startsWith("Pages read:"))
      pageReadSuccess = false;
    if (line.startsWith("Page ")) {
      strAllPages += line + "\n";
      dataPages++;
    }
  }

  file.close();
  vTaskDelay(pdMS_TO_TICKS(100));
  return parseHFData();
}

bool Chameleon::writeFileHF(String filename) {
  FS *fs;
  if (!getFsStorage(fs))
    return false;

  if (!(*fs).exists("/WillyRFID"))
    (*fs).mkdir("/WillyRFID");
  if ((*fs).exists("/WillyRFID/" + filename + ".rfid")) {
    int i = 1;
    filename += "_";
    while ((*fs).exists("/WillyRFID/" + filename + String(i) + ".rfid"))
      i++;
    filename += String(i);
  }
  File file = (*fs).open("/WillyRFID/" + filename + ".rfid", FILE_WRITE);

  if (!file) {
    return false;
  }

  file.println("Filetype: Willy RFID File");
  file.println("Version 1");
  file.println("Device type: " + printableHFUID.piccType);
  file.println("# UID, ATQA and SAK are common for all formats");
  file.println("UID: " + printableHFUID.uid);
  file.println("SAK: " + printableHFUID.sak);
  file.println("ATQA: " + printableHFUID.atqa);
  file.println("# Memory dump");
  file.println("Pages total: " + String(totalPages));
  if (!pageReadSuccess)
    file.println("Pages read: " + String(dataPages));
  file.print(strAllPages);

  file.close();
  vTaskDelay(pdMS_TO_TICKS(100));
  return true;
}

bool Chameleon::readHFDataBlocks() {
  dataPages = 0;
  totalPages = 0;
  strAllPages = "";

  if (isMifareClassic(chmUltra.hfTagData.sak))
    return readMifareClassicDataBlocks();
  if (chmUltra.hfTagData.sak == 0x00)
    return readMifareUltralightDataBlocks();
  return false;
}

void Chameleon::addPage(int page, const uint8_t *data, int size) {
  strAllPages += "Page " + String(page) + ": " +
                 hexToStr(const_cast<uint8_t *>(data), size) + "\n";
  dataPages++;
}

// Leaves in chmUltra.mifareKey the key A that opens this block. The library
// ignores the key given to the read and write commands and always uses that one.
bool Chameleon::findKey(uint8_t block) {
  if (chmUltra.cmdMfReadBlock(block, chmUltra.mifareKey))
    return true; // most cards repeat the key in every sector
  for (const auto &key : known_mifare_keys()) {
    memcpy(chmUltra.mifareKey, key.data(), key.size());
    if (chmUltra.cmdMfReadBlock(block, chmUltra.mifareKey))
      return true;
  }
  return false;
}

bool Chameleon::readMifareClassicDataBlocks() {
  const int sectors = TagLayout::classicSectors(chmUltra.hfTagData.sak);
  totalPages = TagLayout::firstBlock(sectors);

  for (int sector = 0; sector < sectors && !returnToMenu; sector++) {
    const int first = TagLayout::firstBlock(sector);
    progressHandler(sector + 1, sectors, "Lendo setores");
    if (check(EscPress))
      break;
    if (!findKey(first))
      continue; // the other sectors can still be read

    for (int block = first; block < first + TagLayout::sectorSize(sector);
         block++) {
      if (!chmUltra.cmdMfReadBlock(block, chmUltra.mifareKey) ||
          chmUltra.cmdResponse.dataSize < 16)
        continue;
      // The card hides key A: store the one that opened the sector
      if (TagLayout::isTrailer(block))
        memcpy(chmUltra.cmdResponse.data, chmUltra.mifareKey, 6);
      addPage(block, chmUltra.cmdResponse.data, 16);
    }
  }

  return dataPages == totalPages;
}

bool Chameleon::readMifareUltralightDataBlocks() {
  switch (chmUltra.getTagType(chmUltra.hfTagData.sak)) {
  case ChameleonUltra::NTAG_210:
  case ChameleonUltra::MF0UL11:
    totalPages = 20;
    break;
  case ChameleonUltra::NTAG_212:
  case ChameleonUltra::MF0UL21:
    totalPages = 41;
    break;
  case ChameleonUltra::NTAG_213:
    totalPages = 45;
    break;
  case ChameleonUltra::NTAG_215:
    totalPages = 135;
    break;
  case ChameleonUltra::NTAG_216:
    totalPages = 231;
    break;
  default:
    totalPages = 0; // does not say its size: read until it refuses
    break;
  }

  const int limit = totalPages ? totalPages : 256;
  // Each read returns 4 pages
  for (int page = 0; page < limit; page += 4) {
    if (!chmUltra.cmdMfuReadPage(page) || chmUltra.cmdResponse.dataSize < 16)
      break;
    for (int i = 0; i < 4 && page + i < limit; i++)
      addPage(page + i, chmUltra.cmdResponse.data + i * 4, 4);
  }

  if (!totalPages)
    totalPages = std::max(dataPages, 16); // the smallest one has 16 pages
  return dataPages == totalPages;
}

bool Chameleon::writeHFDataBlocks() {
  const bool classic = isMifareClassic(chmUltra.hfTagData.sak);
  if (!classic && chmUltra.hfTagData.sak != 0x00)
    return false;

  uint8_t cc[16] = {};
  for_each_page(strAllPages, [&](int page, byte *data, int size) {
    if (page == 3)
      memcpy(cc, data, size);
    return page < 3;
  });
  const int end = classic ? totalPages : TagLayout::userEnd(totalPages, cc);
  int openSector = -1;
  int written = 0;
  bool success = true;

  // The UID, lock bits, configuration and keys of the tag are never written
  for_each_page(strAllPages, [&](int page, byte *data, int size) {
    if (page >= end || size != (classic ? 16 : 4))
      return true;
    if (classic) {
      if (page == 0 || TagLayout::isTrailer(page))
        return true;
      const int sector = TagLayout::sectorOf(page);
      if (sector != openSector && !findKey(page))
        return success = false;
      openSector = sector;
      success = chmUltra.cmdMfWriteBlock(page, chmUltra.mifareKey, data, 16) &&
                chmUltra.cmdMfReadBlock(page, chmUltra.mifareKey);
    } else {
      if (page < 4)
        return true;
      success = chmUltra.cmdMfuWritePage(page, data, 4) &&
                chmUltra.cmdMfuReadPage(page);
    }
    // Read back: a tag can answer to a write that it did not do
    success = success && chmUltra.cmdResponse.dataSize >= size &&
              memcmp(chmUltra.cmdResponse.data, data, size) == 0;
    written++;
    progressHandler(page + 1, end, "Gravando blocos...");
    return success;
  });

  return success && written > 0;
}

void Chameleon::formatHFData() {
  auto &tag = chmUltra.hfTagData;
  printableHFUID.piccType = chmUltra.getTagTypeStr(tag.sak);
  printableHFUID.sak = hexToStr(&tag.sak, 1);
  printableHFUID.uid = hexToStr(tag.uidByte, tag.size);
  printableHFUID.atqa = hexToStr(tag.atqaByte, 2);

  byte bcc = 0;
  for (byte i = 0; i < tag.size; i++)
    bcc ^= tag.uidByte[i];
  printableHFUID.bcc = hexToStr(&bcc, 1);
}

bool Chameleon::parseHFData() {
  const int size = parse_hex(printableHFUID.uid, hfTagData.uidByte,
                             sizeof(hfTagData.uidByte));
  if (size != 4 && size != 7 && size != 10)
    return false;
  hfTagData.size = size;
  printableHFUID.uid = hexToStr(hfTagData.uidByte, size);
  return parse_hex(printableHFUID.sak, &hfTagData.sak, 1) == 1 &&
         parse_hex(printableHFUID.atqa, hfTagData.atqaByte, 2) == 2;
}

void Chameleon::saveScanResult() {
  FS *fs;
  if (!getFsStorage(fs) || !fs)
    return;

  String filename = "scan_result";

  if (!(*fs).exists("/WillyRFID"))
    (*fs).mkdir("/WillyRFID");
  if (!(*fs).exists("/WillyRFID/Scans"))
    (*fs).mkdir("/WillyRFID/Scans");
  if ((*fs).exists("/WillyRFID/Scans/" + filename + ".rfidscan")) {
    int i = 1;
    filename += "_";
    while (
        (*fs).exists("/WillyRFID/Scans/" + filename + String(i) + ".rfidscan"))
      i++;
    filename += String(i);
  }
  File file =
      (*fs).open("/WillyRFID/Scans/" + filename + ".rfidscan", FILE_WRITE);

  if (!file) {
    return;
  }

  file.println("Filetype: Willy RFID Scan Result");
  for (ScanResult scanResult : _scanned_tags) {
    file.println(scanResult.tagType + " | " + scanResult.uid);
  }

  file.close();
  vTaskDelay(pdMS_TO_TICKS(100));
  return;
}

void Chameleon::fullScanTags() {
  scanLFTags();
  scanHFTags();
}

void Chameleon::delayWithReturn(uint32_t ms) {
  auto tm = millis();
  while (millis() - tm < ms && !returnToMenu) {
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
