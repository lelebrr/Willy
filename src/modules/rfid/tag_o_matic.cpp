/**
 * @file tag_o_matic.cpp
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Read and Write RFID tags
 * @version 0.2
 * @date 2024-08-19
 */

#include "tag_o_matic.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/scrollableTextArea.h"
#include "core/sd_functions.h"
#include <WiFi.h>
#include "esp_task_wdt.h" //Include for Headless mode (long write trigger watchdog in JS)

#include "PN532.h"
#include "RFID2.h"
#include "tag_layout.h"

#define NDEF_DATA_SIZE 100
#define SCAN_DUMP_SIZE 5

TagOMatic::TagOMatic() {
  _initial_state = READ_MODE;
  setup();
}

TagOMatic::TagOMatic(RFID_State initial_state) {
  if (initial_state == CLONE_MODE || initial_state == WRITE_MODE ||
      initial_state == SAVE_MODE) {
    initial_state = READ_MODE;
  }
  _initial_state = initial_state;
  setup();
}

TagOMatic::~TagOMatic() {
  if (_scanned_set.size() > 0) {
    save_scan_result();
    _scanned_set.clear();
    _scanned_tags.clear();
  }
  delete _rfid; // Deallocate memory for _rfid object
}

RFIDInterface *newRfidReader() {
  switch (willyConfigPins.rfidModule) {
  case PN532_I2C_MODULE:
    return new PN532(PN532::CONNECTION_TYPE::I2C);
#ifdef M5STICK
  case PN532_I2C_SPI_MODULE:
    return new PN532(PN532::CONNECTION_TYPE::I2C_SPI);
#endif
  case PN532_SPI_MODULE:
    return new PN532(PN532::CONNECTION_TYPE::SPI);
  case RC522_SPI_MODULE:
    return new RFID2(false);
  case M5_RFID2_MODULE:
  default:
    return new RFID2();
  }
}

void TagOMatic::set_rfid_module() { _rfid = newRfidReader(); }

void TagOMatic::setup() {
  set_rfid_module();

  if (!_rfid->begin()) {
    displayError("Modulo RFID nao encontrado!", true);
    return;
  }

  set_state(_initial_state);
  return loop();
}

void TagOMatic::loop() {
  while (1) {
    if (check(EscPress)) {
      returnToMenu = true;
      break;
    }

    if (check(SelPress)) {
      select_state();
    }

    switch (current_state) {
    case READ_MODE:
      read_card();
      break;
    case SCAN_MODE:
      scan_cards();
      break;
    case CHECK_MODE:
      check_card();
      break;
    case LOAD_MODE:
      load_file();
      break;
    case CLONE_MODE:
      clone_card();
      break;
    case CUSTOM_UID_MODE:
      write_custom_uid();
      break;
    case WRITE_MODE:
      write_data();
      break;
    case WRITE_NDEF_MODE:
      write_ndef_data();
      break;
    case ERASE_MODE:
      erase_card();
      break;
    case IDLE_MODE: // tag loaded, waiting for the menu
      vTaskDelay(pdMS_TO_TICKS(50));
      break;
    case SAVE_MODE:
      save_file();
      break;
    case VIEW_MODE:
      view_dump();
      break;
    case KEYS_MODE:
      test_keys();
      break;
    case COPY_MODE:
      copy_card();
      break;
    }
  }
}

void TagOMatic::select_state() {
  options = {};
  options.emplace_back(_read_uid ? "Copiar para outra tag" : "Copiar tag",
                       [this]() { set_state(COPY_MODE); });
  if (_read_uid) {
    options.emplace_back("Ver conteudo", [this]() { set_state(VIEW_MODE); });
    options.emplace_back("Clonar UID", [this]() { set_state(CLONE_MODE); });
    options.emplace_back("UID Customizado",
                         [this]() { set_state(CUSTOM_UID_MODE); });
    options.emplace_back("Verificar tag", [this]() { set_state(CHECK_MODE); });
    options.emplace_back("Gravar dados", [this]() { set_state(WRITE_MODE); });
    options.emplace_back("Salvar arquivo", [this]() { set_state(SAVE_MODE); });
  }
  options.emplace_back("Ler tag", [this]() { set_state(READ_MODE); });
  options.emplace_back("Escanear tags", [this]() { set_state(SCAN_MODE); });
  options.emplace_back("Carregar arquivo", [this]() { set_state(LOAD_MODE); });
  options.emplace_back("Gravar NDEF", [this]() { set_state(WRITE_NDEF_MODE); });
  options.emplace_back("Testar chaves", [this]() { set_state(KEYS_MODE); });
  options.emplace_back("Apagar tag", [this]() { set_state(ERASE_MODE); });

  loopOptions(options);
}

void TagOMatic::set_state(RFID_State state) {
  current_state = state;
  display_banner();
  if (_scanned_set.size() > 0) {
    save_scan_result();
    _scanned_set.clear();
    _scanned_tags.clear();
  }
  _sourceUID = "";
  _sourcePages = "";

  switch (state) {
  case READ_MODE:
  case LOAD_MODE:
    _read_uid = false;
    break;
  case SCAN_MODE:
    _scanned_set.clear();
    _scanned_tags.clear();
    break;
  case CHECK_MODE:
    _sourceUID = _rfid->printableUID.uid;
    _sourcePages = _rfid->strAllPages;
    padprintln("UID Origem: " + _sourceUID);
    padprintln("");
    break;
  case CLONE_MODE:
    padprintln("Novo UID: " + String(_rfid->printableUID.uid));
    padprintln("SAK: " + String(_rfid->printableUID.sak));
    padprintln("");
    break;
  case WRITE_MODE:
    if (!_rfid->pageReadSuccess)
      padprintln("[!] Blocos de dados incompletos");
    padprintln(String(_rfid->dataPages) + " paginas de dados para gravar");
    padprintln("");
    break;
  case WRITE_NDEF_MODE:
    _ndef_created = false;
    break;
  case KEYS_MODE:
    _read_uid = false;
    padprintln("Aproxime um cartao MIFARE Classic");
    break;
  case SAVE_MODE:
  case ERASE_MODE:
  case CUSTOM_UID_MODE:
  case VIEW_MODE:
  case IDLE_MODE:
  case COPY_MODE:
    break;
  }
  delay(300);
}

void TagOMatic::display_banner() {
  drawMainBorderWithTitle("TAG-O-MATIC");

  switch (current_state) {
  case READ_MODE:
    printSubtitle("MODO LEITURA");
    break;
  case SCAN_MODE:
    printSubtitle("MODO SCAN");
    break;
  case CHECK_MODE:
    printSubtitle("MODO VERIFICAR");
    break;
  case LOAD_MODE:
    printSubtitle("MODO CARREGAR");
    break;
  case CLONE_MODE:
    printSubtitle("MODO CLONAR");
    break;
  case CUSTOM_UID_MODE:
    printSubtitle("MODO UID CUST.");
    break;
  case ERASE_MODE:
    printSubtitle("MODO APAGAR");
    break;
  case WRITE_MODE:
    printSubtitle("MODO GRAVAR DADOS");
    break;
  case WRITE_NDEF_MODE:
    printSubtitle("MODO GRAVAR NDEF");
    break;
  case SAVE_MODE:
    printSubtitle("MODO SALVAR");
    break;
  case IDLE_MODE:
  case VIEW_MODE:
    printSubtitle("CONTEUDO DA TAG");
    break;
  case KEYS_MODE:
    printSubtitle("TESTAR CHAVES");
    break;
  case COPY_MODE:
    printSubtitle("COPIAR TAG");
    break;
  }

  tft.setTextSize(FP);
  padprintln("");
  tft.setTextColor(getColorVariation(willyConfig.priColor),
                   willyConfig.bgColor);
  padprintln("Pressione [OK] para mudar.");
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
  if (!sdcardMounted)
    padprintln("[!] Sem cartao SD: salva na memoria interna");
  padprintln("");
}

void TagOMatic::dump_card_details() {
  padprintln("Tipo Disp.: " + String(_rfid->printableUID.picc_type));
  if (_rfid->printableUID.picc_type != "FeliCa") {
    padprintln("UID: " + String(_rfid->printableUID.uid));
    padprintln("ATQA: " + _rfid->printableUID.atqa);
    padprintln("SAK: " + _rfid->printableUID.sak);
  } else {
    padprintln("IDm: " + _rfid->printableUID.uid);
    padprintln("PMm: " + _rfid->printableUID.sak);
    padprintln("Codigo Sys: " + _rfid->printableUID.atqa);
  }
  if (_rfid->totalPages > 0)
    padprintln("Lidas: " + String(_rfid->dataPages) + "/" +
               String(_rfid->totalPages));
  const String ndef = _rfid->ndef_text();
  if (!ndef.isEmpty())
    padprintln(ndef.substring(0, ndef.indexOf('\n')));
  if (_rfid->pageReadStatus != RFIDInterface::SUCCESS)
    padprintln("[!] " + _rfid->statusMessage(_rfid->pageReadStatus));
}

void TagOMatic::dump_check_details() {
  padprintln("UID Origem: " + _sourceUID);
  padprintln("");

  padprintln("UID: " +
             String(_sourceUID == _rfid->printableUID.uid ? "OK" : "NAO OK"));
  padprintln("Dados: " +
             String(_sourcePages == _rfid->strAllPages ? "OK" : "NAO OK"));
  padprintln("");

  if (_rfid->pageReadStatus != RFIDInterface::SUCCESS)
    padprintln("[!] " + _rfid->statusMessage(_rfid->pageReadStatus));
}

void TagOMatic::dump_ndef_details() {
  if (!_ndef_created)
    return;

  String payload_type = "";
  switch (_rfid->ndefMessage.payloadType) {
  case RFIDInterface::NDEF_URI:
    payload_type = "URI";
    break;
  case RFIDInterface::NDEF_TEXT:
    payload_type = "Texto";
    break;
  default:
    payload_type = "WiFi";
  }

  padprintln("Tipo: " + payload_type);
  padprintln("Tamanho: " + String(_rfid->ndefMessage.payloadSize) +
             " bytes");
}

void TagOMatic::dump_scan_results() {
  for (int i = _scanned_tags.size(); i > 0; i--) {
    if (_scanned_tags.size() > SCAN_DUMP_SIZE &&
        i <= (int)(_scanned_tags.size() - SCAN_DUMP_SIZE))
      return;
    padprintln(String(i) + ": " + _scanned_tags[i - 1]);
  }
}

void TagOMatic::read_card() {
  if (millis() - _lastReadTime < 500)
    return;

  // ISO14443A first, then FeliCa when the module supports it
  if (_rfid->read() != RFIDInterface::SUCCESS &&
      _rfid->read(1) != RFIDInterface::SUCCESS)
    return;

  display_banner();
  dump_card_details();

  _read_uid = true;
  _lastReadTime = millis();
  delayWithReturn(200); // Reduzido para resposta mais rápida
}

void TagOMatic::scan_cards() {
  // Only the identification: no need to dump the memory of every tag
  if (_rfid->read_uid() != RFIDInterface::SUCCESS &&
      _rfid->read_uid(1) != RFIDInterface::SUCCESS)
    return;

  if (!_scanned_set.insert(_rfid->printableUID.uid).second)
    return;
  _scanned_tags.push_back(_rfid->printableUID.uid);

  display_banner();
  dump_scan_results();

  delayWithReturn(200);
}

void TagOMatic::check_card() {
  if (millis() - _lastReadTime < 2000)
    return;

  if (_rfid->read() != RFIDInterface::SUCCESS &&
      _rfid->read(1) != RFIDInterface::SUCCESS)
    return;

  display_banner();
  dump_check_details();

  _lastReadTime = millis();
  delayWithReturn(500);
}

// Shows how a write ended and goes back to reading. False when there is still
// no tag in the field, so the caller keeps waiting for it.
bool TagOMatic::finish_operation(int result, const char *success) {
  if (result == RFIDInterface::TAG_NOT_PRESENT)
    return false;
  if (result == RFIDInterface::SUCCESS)
    displaySuccess(success);
  else
    displayError(RFIDInterface::statusMessage(result));
  delayWithReturn(1500);
  set_state(READ_MODE);
  return true;
}

void TagOMatic::clone_card() {
  int result = _rfid->clone();
  if (result == RFIDInterface::NOT_IMPLEMENTED) {
    // No way to change the UID of this tag: copy the data instead
    finish_operation(_rfid->write(), "Dados gravados (UID nao muda nesta tag)");
  } else if (result == RFIDInterface::FAILURE) {
    displayError("UID nao mudou: o cartao nao e regravavel");
    delayWithReturn(1500);
    set_state(READ_MODE);
  } else {
    finish_operation(result, "UID gravado e conferido");
  }
}

// Reads the original, asks for the new tag and writes all it accepts
void TagOMatic::copy_card() {
  using Rfid = RFIDInterface;
  auto wait_for = [](auto ready) {
    while (!ready()) {
      if (check(EscPress))
        return false;
      delay(50);
    }
    return true;
  };

  if (!_read_uid) {
    padprintln("1. Aproxime a tag ORIGINAL");
    if (!wait_for([&]() { return _rfid->read() == Rfid::SUCCESS; }))
      return set_state(READ_MODE);
    _read_uid = true;
    // Kept on the card, to copy again without the original
    String name = _rfid->printableUID.uid;
    name.replace(" ", "");
    if (sdcardMounted && !SD.exists("/WillyRFID/" + name + ".rfid"))
      _rfid->save(name);
  }
  const bool classic = TagLayout::classicSectors(_rfid->uid.sak) > 0;
  if (_rfid->printableUID.picc_type == "FeliCa" ||
      (!classic && _rfid->strAllPages.isEmpty())) {
    displayError("Esta tag nao pode ser copiada", true);
    return set_state(READ_MODE);
  }

  int keys = classic ? -1 : 0;
  if (classic) {
    options = {
        {"UID, dados e chaves", [&]() { keys = 1; }},
        {"So UID e dados", [&]() { keys = 0; }},
    };
    loopOptions(options, MENU_TYPE_SUBMENU, "O que copiar?");
  }
  if (keys < 0)
    return set_state(READ_MODE);

  display_banner();
  dump_card_details();
  padprintln("");
  padprintln("2. RETIRE a tag original");
  int away = 0; // in a row, one missed answer is not enough
  if (!wait_for([&]() {
        away = _rfid->tag_in_field() ? 0 : away + 1;
        return away >= 5;
      }))
    return set_state(READ_MODE);
  padprintln("3. Aproxime a tag NOVA");
  if (!wait_for([&]() { return _rfid->tag_in_field(); }))
    return set_state(READ_MODE);

  // A refused step can leave the tag asleep for a moment
  auto step = [&](int (Rfid::*operation)()) {
    int result = Rfid::TAG_NOT_PRESENT;
    for (int i = 0; i < 5 && result == Rfid::TAG_NOT_PRESENT; i++) {
      result = (_rfid->*operation)();
      if (result == Rfid::TAG_NOT_PRESENT)
        delay(100);
    }
    return result;
  };
  const int uid = step(&Rfid::clone);
  int data = Rfid::TAG_NOT_PRESENT;
  for (int i = 0; i < 5 && data == Rfid::TAG_NOT_PRESENT; i++) {
    data = _rfid->write();
    if (data == Rfid::TAG_NOT_PRESENT)
      delay(100);
  }
  // Keys last, and only over good data: they can close the sector
  const bool withKeys = keys && data == Rfid::SUCCESS;
  const int trailers = withKeys ? step(&Rfid::write_keys) : Rfid::CANCELLED;

  current_state = IDLE_MODE;
  drawMainBorderWithTitle("COPIAR TAG");
  printSubtitle(data == Rfid::SUCCESS ? "RESULTADO" : "COPIA FALHOU");
  padprintln("");
  if (uid == Rfid::FAILURE || uid == Rfid::NOT_IMPLEMENTED)
    padprintln("UID: NAO MUDOU. A tag nova nao e \"magic\", o UID dela e fixo.");
  else
    padprintln("UID: " + String(uid == Rfid::SUCCESS ? "igual ao original"
                                                     : Rfid::statusMessage(uid)));
  padprintln("Dados: " + String(data == Rfid::SUCCESS
                                    ? "gravados e conferidos"
                                    : Rfid::statusMessage(data)));
  if (keys)
    padprintln("Chaves: " +
               String(!withKeys                     ? "nao gravadas"
                      : trailers == Rfid::SUCCESS ? "gravadas e conferidas"
                                                  : Rfid::statusMessage(trailers)));
  if (!_rfid->pageReadSuccess)
    padprintln("[!] So " + String(_rfid->dataPages) + " de " +
               String(_rfid->totalPages) + " blocos da original foram lidos");
  padprintln("");
  padprintln("[OK] menu   [ESC] sair");
}

void TagOMatic::write_custom_uid() {
  const int digits = _rfid->uid.size * 2;
  String custom_uid = hex_keyboard("", digits, "UID (hex):");

  custom_uid.trim();
  custom_uid.toUpperCase();

  display_banner();

  bool valid = (int)custom_uid.length() == digits;
  for (char c : custom_uid)
    valid = valid && isxdigit(c);
  if (!valid) {
    if (custom_uid != "\x1B")
      displayError("UID invalido: use " + String(digits) + " digitos", true);
    set_state(READ_MODE);
    return;
  }

  String printable;
  for (int i = 0; i < digits; i += 2) {
    const String digit = custom_uid.substring(i, i + 2);
    _rfid->uid.uidByte[i / 2] = strtoul(digit.c_str(), NULL, 16);
    printable += (i ? " " : "") + digit;
  }
  _rfid->printableUID.uid = printable;

  delayWithReturn(200);
  set_state(CLONE_MODE);
}

void TagOMatic::erase_card() {
  finish_operation(_rfid->erase(), "Tag apagada");
}

void TagOMatic::write_data() {
  const bool felica = _rfid->printableUID.picc_type == "FeliCa";
  finish_operation(_rfid->write(felica ? 1 : 0), "Dados gravados e conferidos");
}

void TagOMatic::write_ndef_data() {
  if (!_ndef_created) {
    create_ndef_message();
    if (!_ndef_created) // cancelled
      return set_state(READ_MODE);
    display_banner();
    dump_ndef_details();
  }
  finish_operation(_rfid->write_ndef(), "NDEF gravado e conferido");
}

void TagOMatic::view_dump() {
  const String ndef = _rfid->ndef_text();
  String pages = _rfid->strAllPages;
  pages.replace("Page ", ""); // leaves more room for the data
  ScrollableTextArea area("CONTEUDO DA TAG");
  area.fromString("UID: " + _rfid->printableUID.uid + "\n" +
                  _rfid->printableUID.picc_type + "\n" +
                  (ndef.isEmpty() ? String("Sem NDEF legivel\n") : ndef) +
                  pages);
  area.show();
  // Keeps the tag loaded, so it can still be saved or written
  current_state = IDLE_MODE;
  display_banner();
  dump_card_details();
}

void TagOMatic::test_keys() {
  const int result = _rfid->find_keys();
  if (result == RFIDInterface::TAG_NOT_PRESENT)
    return;
  if (result == RFIDInterface::NOT_IMPLEMENTED) {
    finish_operation(result, "");
    return;
  }

  const String report = _rfid->key_report();
  String uid_str = _rfid->printableUID.uid;
  uid_str.replace(" ", "");
  const String path = save_text("keys_" + uid_str, ".txt",
                                "UID: " + _rfid->printableUID.uid +
                                    "\nSetor Chave A Chave B\n" + report);

  ScrollableTextArea area("CHAVES");
  area.fromString(RFIDInterface::statusMessage(result) + "\n" +
                  (path.isEmpty() ? String("Nao foi salvo no cartao")
                                  : "Salvo em " + path) +
                  "\nSetor Chave A Chave B\n" + report);
  area.show();
  set_state(READ_MODE);
}

void TagOMatic::create_ndef_message() {
  options = {
      {"Texto", [this]() { create_ndef_text(); }},
      {"URL", [this]() { create_ndef_url(); }},
      {"WiFi", [this]() { create_ndef_wifi(); }},
  };

  loopOptions(options);
}

// Copies the text after `offset` bytes of the payload already filled in
void TagOMatic::finish_ndef(const String &text, byte offset) {
  auto &message = _rfid->ndefMessage;
  memcpy(message.payload + offset, text.c_str(), text.length());
  message.header = 0xD1;
  message.tnf = 1;
  message.payloadSize = text.length() + offset;
  message.messageSize = message.payloadSize + 4;
  _ndef_created = true;
}

void TagOMatic::create_ndef_text() {
  String text = keyboard("", NDEF_DATA_SIZE, "Texto:");
  if (text.isEmpty() || text == "\x1B")
    return;
  _rfid->ndefMessage.payloadType = RFIDInterface::NDEF_TEXT;
  memcpy(_rfid->ndefMessage.payload, "\x02pt", 3); // language size and code
  finish_ndef(text, 3);
}

// An Android phone that touches the tag offers to join the network
void TagOMatic::create_ndef_wifi() {
  static const char TYPE[] = "application/vnd.wfa.wsc";
  const String ssid = keyboard(WiFi.SSID(), 32, "Nome da rede:");
  if (ssid.isEmpty() || ssid == "\x1B")
    return;
  const String password = keyboard(willyConfig.getWifiPassword(ssid), 63,
                                   "Senha (vazio = aberta):");
  if (password == "\x1B")
    return;
  if (!password.isEmpty() && password.length() < 8) {
    displayError("A senha tem no minimo 8 letras", true);
    return;
  }

  const std::string content =
      TagLayout::wifiCredential(ssid.c_str(), password.c_str());
  auto &message = _rfid->ndefMessage;
  const size_t typeLength = sizeof(TYPE) - 1;
  message.header = 0xD2;
  message.tnf = typeLength;
  message.payloadType = TYPE[0];
  memcpy(message.payload, TYPE + 1, typeLength - 1);
  memcpy(message.payload + typeLength - 1, content.data(), content.size());
  message.payloadSize = content.size();
  message.messageSize = content.size() + typeLength + 3;
  _ndef_created = true;
}

void TagOMatic::create_ndef_url() {
  // The position of each prefix is its code in the NDEF standard
  static const char *const prefixes[] = {"Sem prefixo", "http://www.",
                                         "https://www.", "http://", "https://",
                                         "tel:", "mailto:"};
  int code = -1;
  options = {};
  for (int i = 1; i <= 6; i++)
    options.emplace_back(prefixes[i], [&code, i]() { code = i; });
  options.emplace_back(prefixes[0], [&code]() { code = 0; });
  loopOptions(options);
  if (code < 0)
    return;

  const String prefix = code ? prefixes[code] : "";
  String url = keyboard(prefix, NDEF_DATA_SIZE, "URL:");
  if (url.isEmpty() || url == "\x1B" || url == prefix)
    return;
  if (url.startsWith(prefix))
    url = url.substring(prefix.length());
  else
    code = 0; // the prefix was changed on the keyboard: store it all

  _rfid->ndefMessage.payloadType = RFIDInterface::NDEF_URI;
  _rfid->ndefMessage.payload[0] = code;
  finish_ndef(url, 1);
}

void TagOMatic::load_file() {
  display_banner();

  const int result = _rfid->load();
  if (result == RFIDInterface::CANCELLED)
    return set_state(READ_MODE);
  if (result != RFIDInterface::SUCCESS) {
    displayError("Arquivo nao e de uma tag valida", true);
    return set_state(READ_MODE);
  }

  _read_uid = true;
  current_state = IDLE_MODE;
  display_banner();
  dump_card_details();
  displaySuccess("Arquivo carregado");
  delay(500);

  options = {
      {"Copiar para outra tag", [this]() { set_state(COPY_MODE); }},
      {"Ver conteudo", [this]() { set_state(VIEW_MODE); }},
      {"Clonar UID", [this]() { set_state(CLONE_MODE); }},
      {"Gravar dados", [this]() { set_state(WRITE_MODE); }},
      {"Verificar tag", [this]() { set_state(CHECK_MODE); }},
  };
  loopOptions(options);
}

void TagOMatic::save_file() {
  String uid_str = _rfid->printableUID.uid;
  uid_str.replace(" ", "");
  String filename = keyboard(uid_str, 30, "Nome do arquivo:");

  // Back to idle, not to reading, so the tag stays loaded
  current_state = IDLE_MODE;
  display_banner();
  dump_card_details();
  if (filename == "\x1B" || filename.isEmpty())
    return;

  if (_rfid->save(filename) == RFIDInterface::SUCCESS)
    displaySuccess("Salvo em " + _rfid->lastSavedPath);
  else
    displayError("Erro ao gravar arquivo");
  delayWithReturn(1500);
}

void TagOMatic::save_scan_result() {
  String text = "Filetype: Willy RFID Scan Result\n";
  for (const String &uid : _scanned_tags)
    text += uid + "\n";
  save_text("scan_result", ".rfidscan", text);
}

String TagOMatic::save_text(const String &name, const char *extension,
                            const String &text) {
  FS *fs;
  if (!getFsStorage(fs))
    return "";
  if (!fs->exists("/WillyRFID"))
    fs->mkdir("/WillyRFID");
  if (!fs->exists("/WillyRFID/Scans"))
    fs->mkdir("/WillyRFID/Scans");

  const String base = "/WillyRFID/Scans/" + name;
  String path = base + extension;
  for (int i = 1; fs->exists(path); i++)
    path = base + "_" + String(i) + extension;

  File file = fs->open(path, FILE_WRITE);
  if (!file)
    return "";
  const bool complete = file.print(text) == text.length();
  file.close();
  return complete ? path : String();
}

// ========== MOD FOR JS INTERPRETER ========== Senape3000
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
TagOMatic::TagOMatic(bool headless_mode) {
  // Constructor for headless mode (without UI)
  // Does NOT call setup() and does NOT launch loop()
  set_rfid_module();
  if (_rfid) {
    _rfid->begin();
  }
}

String TagOMatic::read_tag_headless(int timeout_seconds) {
  if (!_rfid)
    return "";

  uint32_t startTime = millis();
  int readStatus = RFIDInterface::TAG_NOT_PRESENT;

  while ((millis() - startTime) < (uint32_t)(timeout_seconds * 1000)) {
    readStatus = _rfid->read();

    if (readStatus == RFIDInterface::SUCCESS) {
      // Build JSON-like string with all the data
      String result = "{";
      result += "\"uid\":\"" + _rfid->printableUID.uid + "\",";
      result += "\"type\":\"" + _rfid->printableUID.picc_type + "\",";
      result += "\"sak\":\"" + _rfid->printableUID.sak + "\",";
      result += "\"atqa\":\"" + _rfid->printableUID.atqa + "\",";
      result += "\"bcc\":\"" + _rfid->printableUID.bcc + "\",";
      String pages = _rfid->strAllPages;
      pages.replace("\n", "\\n"); // a raw line break is not valid JSON
      result += "\"pages\":\"" + pages + "\",";
      result += "\"totalPages\":" + String(_rfid->totalPages);
      result += "}";
      return result;
    }

    delay(100);
  }

  return ""; // Timeout
}

String TagOMatic::read_uid_headless(int timeout_seconds) {
  if (!_rfid)
    return "";

  uint32_t startTime = millis();
  int readStatus = RFIDInterface::TAG_NOT_PRESENT;

  while ((millis() - startTime) < (uint32_t)(timeout_seconds * 1000)) {
    readStatus = _rfid->read_uid();

    if (readStatus == RFIDInterface::SUCCESS) {
      return _rfid->printableUID.uid;
    }

    delay(100);
  }

  return ""; // Timeout
}

int TagOMatic::write_tag_headless(int timeout_seconds) {
  if (!_rfid)
    return RFIDInterface::TAG_NOT_PRESENT;
  if (_rfid->printableUID.uid.isEmpty())
    return RFIDInterface::TAG_NOT_PRESENT;

  esp_task_wdt_deinit();

  uint32_t startTime = millis();
  int finalResult = RFIDInterface::TAG_NOT_PRESENT;

  while (millis() - startTime < (uint32_t)(timeout_seconds * 1000)) {
    int writeStatus;
    if (_rfid->printableUID.picc_type != "FeliCa") {
      writeStatus = _rfid->write();
    } else {
      writeStatus = _rfid->write(1);
    }

    if (writeStatus != RFIDInterface::TAG_NOT_PRESENT) {
      finalResult = writeStatus;
      break;
    }

    delay(200);
  }

  esp_task_wdt_config_t config = {.timeout_ms = 5000,
                                  .idle_core_mask = (1 << 0) | (1 << 1),
                                  .trigger_panic = true};

  (void)esp_task_wdt_init(&config);

  return finalResult;
}

String TagOMatic::save_file_headless(String filename) {
  if (!_rfid)
    return "";

  // Check for valid data
  if (_rfid->printableUID.uid.isEmpty()) {
    return ""; // No data to save
  }

  // Call existing save function
  int result = _rfid->save(filename);

  if (result == RFIDInterface::SUCCESS) {
    // Return the real path save() used (may carry a _N suffix after collision)
    return _rfid->lastSavedPath;
  }

  return ""; // Error
}

int TagOMatic::load_file_headless(String filename) {
  if (!_rfid)
    return RFIDInterface::TAG_NOT_PRESENT;

  FS *fs;
  if (!getFsStorage(fs))
    return RFIDInterface::FAILURE;

  if (!filename.endsWith(".rfid")) {
    filename += ".rfid";
  }

  String filepath = "/WillyRFID/" + filename;

  if (!(*fs).exists(filepath)) {
    return RFIDInterface::TAG_NOT_PRESENT; // File not found
  }

  return _rfid->load_from(filepath);
}

#endif

void TagOMatic::delayWithReturn(uint32_t ms) {
  auto tm = millis();
  while (millis() - tm < ms && !returnToMenu) {
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
