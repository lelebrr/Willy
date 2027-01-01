/**
 * @file rfid125.cpp
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Read RFID 125kHz tags
 * @version 0.1
 * @date 2024-08-13
 */

#include "rfid125.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/type_convertion.h"
#include "tag_dump.h"
#include <globals.h>

RFID125::~RFID125() { delete _stream; }

RFID125::RFID125() {
  _initial_state = READ_MODE;
  setup();
}

RFID125::RFID125(RFID125_State initial_state) {
  if (initial_state == SAVE_MODE) {
    initial_state = READ_MODE;
  }
  _initial_state = initial_state;
  setup();
}

void RFID125::setup() {
  _stream = new HardwareSerial(1);
  _stream->begin(9600, SERIAL_8N1, RFID125_RX_PIN, RFID125_TX_PIN);

  set_state(_initial_state);
  delay(500);
  return loop();
}

void RFID125::loop() {
  while (1) {
    if (check(EscPress)) {
      _stream->end();
      returnToMenu = true;
      break;
    }

    if (check(SelPress)) {
      select_state();
    }

    switch (_current_state) {
    case READ_MODE:
      read_card();
      break;
    case SAVE_MODE:
      save_file();
      break;
    }
  }
}

void RFID125::select_state() {
  options = {};
  if (_tag_read) {
    options.push_back({"Salvar arquivo", [this]() { set_state(SAVE_MODE); }});
  }
  options.push_back({"Ler tag", [this]() { set_state(READ_MODE); }});
  loopOptions(options);
}

void RFID125::set_state(RFID125_State state) {
  _current_state = state;
  display_banner();
  switch (state) {
  case READ_MODE:
    _tag_read = false;
    break;
  case SAVE_MODE:
    break;
  }
}

void RFID125::cls() {
  drawMainBorder();
  tft.setCursor(10, 28);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
}

void RFID125::display_banner() {
  cls();
  tft.setTextSize(FM);
  padprintln("RFID 125kHz");
  tft.setTextSize(FP);

  switch (_current_state) {
  case READ_MODE:
    padprintln("             MODO LEITURA");
    padprintln("             ---------");
    break;
  case SAVE_MODE:
    padprintln("             MODO SALVAR");
    padprintln("             ---------");
    break;
  }

  tft.setTextSize(FP);
  padprintln("");
  padprintln("Pressione [OK] muda modo.");
  padprintln("");
  padprintln("");
}

void RFID125::dump_card_details() {
  const uint32_t id =
      (uint32_t)_uid[1] << 24 | _uid[2] << 16 | _uid[3] << 8 | _uid[4];
  char decimal[24];
  padprintln("UID: " + _printable_data);
  // The two numbers usually printed on the card
  snprintf(decimal, sizeof(decimal), "%010lu", (unsigned long)id);
  padprintln("Decimal: " + String(decimal));
  snprintf(decimal, sizeof(decimal), "%03u,%05u", _uid[2], _uid[3] << 8 | _uid[4]);
  padprintln("Impresso: " + String(decimal));
}

void RFID125::read_card() {
  if (!read_card_data())
    return;

  display_banner();
  format_data();
  dump_card_details();
  _tag_read = true;
  delay(500);

  clear_stream();
}

bool RFID125::read_card_data() {
  // Drops everything up to the start of a packet
  while (_stream->available() && _stream->peek() != RFID125_START_MARK)
    _stream->read();
  if (!_stream->available())
    return false;

  char buff[RFID125_PACKET_SIZE];
  if (_stream->readBytes(buff, sizeof(buff)) != sizeof(buff) ||
      buff[RFID125_PACKET_SIZE - 1] != RFID125_END_MARK)
    return false;

  // 5 bytes of data and their XOR, in hex
  byte data[RFID125_UID_SIZE + 1];
  String hex;
  for (int i = 1; i <= (int)sizeof(data) * 2; i++)
    hex += buff[i];
  if (parse_hex(hex, data, sizeof(data)) != sizeof(data))
    return false;
  byte checksum = 0;
  for (byte value : data)
    checksum ^= value;
  if (checksum != 0)
    return false;

  memcpy(_tag_data, buff, sizeof(buff));
  memcpy(_uid, data, sizeof(_uid));
  return true;
}

void RFID125::clear_stream() {
  while (_stream->available())
    _stream->read();
}

void RFID125::save_file() {
  String data = _printable_data;
  data.replace(" ", "");
  String filename = keyboard(data, 30, "Nome arq:");

  display_banner();

  if (filename == "\x1B" || filename.isEmpty())
    return set_state(READ_MODE);

  if (write_file(filename)) {
    displaySuccess("Arquivo salvo.");
  } else {
    displayError("Erro ao gravar arq.");
  }
  delay(1000);
  set_state(READ_MODE);
}

bool RFID125::write_file(String filename) {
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

  String file_data = "";
  for (uint8_t i = 0; i < (uint8_t)RFID125_PACKET_SIZE; i++) {
    file_data += _tag_data[i] < 0x10 ? " 0" : " ";
    file_data += String(_tag_data[i], HEX);
  }
  file_data.trim();
  file_data.toUpperCase();

  file.println("Filetype: Willy RFID 125kHz File");
  file.println("Version 1");
  file.println("UID: " + _printable_data); // read by the Chameleon LF loader
  file.println("DATA: " + file_data);
  file.println("ASCII: " + _printable_data);
  file.println("CHECKSUM: " + _printable_checksum);

  file.close();
  delay(100);
  return true;
}

void RFID125::format_data() {
  _printable_data = hexToStr(_uid, sizeof(_uid));
  _printable_checksum = String(_tag_data[RFID125_PACKET_SIZE - 3]);
  _printable_checksum += String(_tag_data[RFID125_PACKET_SIZE - 2]);
  _printable_checksum.toUpperCase();
}
