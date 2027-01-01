#include "RFIDInterface.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/type_convertion.h"
#include "tag_dump.h"
#include "tag_layout.h"
#include "willy_logger.h"

using namespace TagLayout;

#define RFID_FOLDER "/WillyRFID"
#define KEY_DICTIONARY RFID_FOLDER "/dicionario.dic"
#define FELICA_BLOCKS 14 // S_PAD0..S_PAD13 of FeliCa Lite

static const std::array<byte, 6> DEFAULT_KEYS[] = {
    {{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}}, {{0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5}},
    {{0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7}}, {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {{0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5}}, {{0x4D, 0x3A, 0x99, 0xC3, 0x51, 0xDD}},
    {{0x1A, 0x98, 0x2C, 0x7E, 0x45, 0x9A}}, {{0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF}},
    {{0xA0, 0xB0, 0xC0, 0xD0, 0xE0, 0xF0}}, {{0x71, 0x4C, 0x5C, 0x88, 0x6E, 0x97}},
    {{0x58, 0x7E, 0xE5, 0xF9, 0x35, 0x0F}}, {{0xA0, 0x47, 0x8C, 0xC3, 0x90, 0x91}},
    {{0x53, 0x3C, 0xB6, 0xC7, 0x23, 0xF6}}, {{0x8F, 0xD0, 0xA4, 0xF2, 0x56, 0xE9}},
    {{0xA6, 0x45, 0x98, 0xA7, 0x74, 0x78}}, {{0x26, 0x94, 0x0B, 0x21, 0xFF, 0x5D}},
    {{0xFC, 0x00, 0x01, 0x87, 0x78, 0xF7}}, {{0x00, 0x00, 0x0F, 0xFE, 0x24, 0x88}}};

std::vector<std::array<byte, 6>> known_mifare_keys() {
  std::vector<std::array<byte, 6>> keys(std::begin(DEFAULT_KEYS),
                                        std::end(DEFAULT_KEYS));
  std::array<byte, 6> key;
  for (const String &text : willyConfig.mifareKeys)
    if (parse_hex(text, key.data(), 6) == 6)
      keys.push_back(key);
  return keys;
}

static bool same_uid(const RFIDInterface::Uid &a, const RFIDInterface::Uid &b) {
  return a.size == b.size && memcmp(a.uidByte, b.uidByte, a.size) == 0;
}

String RFIDInterface::statusMessage(int status) {
  switch (status) {
  case SUCCESS:
    return "Sucesso";
  case FAILURE:
    return "Falha ao acessar blocos de dados";
  case TAG_NOT_PRESENT:
    return "Tag nao encontrada";
  case TAG_NOT_MATCH:
    return "Tipos de tag diferentes";
  case TAG_AUTH_ERROR:
    return "Ha setores com chave desconhecida";
  case NOT_IMPLEMENTED:
    return "Operacao nao suportada nesta tag";
  case TAG_TOO_SMALL:
    return "Os dados nao cabem nesta tag";
  case CANCELLED:
    return "Cancelado";
  default:
    return "";
  }
}

/////////////////////////////////////////////////////////////////////////////////////
// Selection and keys
/////////////////////////////////////////////////////////////////////////////////////

// A refused command puts the tag to sleep: wake the same one up again
bool RFIDInterface::reselect() {
  const Uid before = target;
  for (int i = 0; i < 4; i++) {
    if (select() && same_uid(before, target))
      return true;
    delay(5);
  }
  target = before;
  return false;
}

void RFIDInterface::reset_keys(int sectors) {
  if ((int)_sectorKeys.size() == sectors && same_uid(_keysOwner, target))
    return;
  _sectorKeys.assign(sectors, SectorKeys{});
  _keysOwner = target;
}

bool RFIDInterface::try_key(byte block, bool useKeyB, const byte *key) {
  if (authenticate(block, useKeyB, key))
    return true;
  reselect();
  return false;
}

// Authenticates a sector with key A or B, searching for the key when asked to
bool RFIDInterface::open_sector(int sector, bool useKeyB, bool search) {
  const byte block = firstBlock(sector);
  SectorKeys &keys = _sectorKeys[sector];
  // The key can be stale: a copy has the UID of the original, not its keys
  if (keys.known[useKeyB] && try_key(block, useKeyB, keys.key[useKeyB]))
    return true;
  if (!search)
    return false;

  auto found = [&](const byte *key) {
    if (!try_key(block, useKeyB, key))
      return false;
    memcpy(keys.key[useKeyB], key, 6);
    keys.known[useKeyB] = true;
    return true;
  };

  // Most cards repeat the same key in every sector
  for (int s = sector - 1; s >= 0; s--) {
    if (_sectorKeys[s].known[useKeyB]) {
      if (found(_sectorKeys[s].key[useKeyB]))
        return true;
      break;
    }
  }
  for (const auto &key : known_mifare_keys())
    if (found(key.data()))
      return true;
  return false;
}

int RFIDInterface::find_keys() {
  if (!select())
    return TAG_NOT_PRESENT;
  uid = target;
  format_data();
  const int sectors = classicSectors(target.sak);
  if (!sectors) {
    release();
    return NOT_IMPLEMENTED;
  }

  reset_keys(sectors);
  int status = SUCCESS;
  for (int s = 0; s < sectors && status != CANCELLED; s++) {
    progressHandler(s + 1, sectors, "Testando chaves");
    for (bool useKeyB : {false, true}) {
      if (!open_sector(s, useKeyB))
        status = TAG_AUTH_ERROR;
      if (check(EscPress)) {
        status = CANCELLED;
        break;
      }
    }
    if (!reselect()) {
      release();
      return TAG_NOT_PRESENT;
    }
  }
  if (status == TAG_AUTH_ERROR)
    status = try_dictionary();
  release();

  // Remembered, so that reading and copying this card find them again
  for (const SectorKeys &keys : _sectorKeys)
    for (int k = 0; k < 2; k++)
      if (keys.known[k]) {
        String text = hexToStr((uint8_t *)keys.key[k], 6);
        text.replace(" ", "");
        if (!willyConfig.mifareKeys.count(text))
          willyConfig.addMifareKey(text);
      }
  return status;
}

// Big key list on the SD card, one key per line. Read line by line: it does
// not have to fit in the memory.
int RFIDInterface::try_dictionary() {
  if (!sdcardMounted)
    return TAG_AUTH_ERROR;
  File file = SD.open(KEY_DICTIONARY, FILE_READ);
  if (!file)
    return TAG_AUTH_ERROR;

  int status = TAG_AUTH_ERROR;
  for (uint32_t line = 0; status == TAG_AUTH_ERROR && file.available(); line++) {
    if (line % 16 == 0)
      progressHandler(file.position(), file.size(), "Dicionario do SD");
    String text = file.readStringUntil('\n');
    text = text.substring(0, 12);
    byte key[6];
    if (parse_hex(text, key, 6) != 6)
      continue;
    status = SUCCESS;
    for (size_t s = 0; s < _sectorKeys.size(); s++) {
      for (bool useKeyB : {false, true}) {
        SectorKeys &keys = _sectorKeys[s];
        if (keys.known[useKeyB])
          continue;
        if (try_key(firstBlock(s), useKeyB, key)) {
          memcpy(keys.key[useKeyB], key, 6);
          keys.known[useKeyB] = true;
        } else {
          status = TAG_AUTH_ERROR;
        }
      }
    }
    if (check(EscPress))
      status = CANCELLED;
    else if (!reselect())
      status = TAG_NOT_PRESENT;
  }
  file.close();
  return status;
}

String RFIDInterface::key_report() const {
  String report;
  for (size_t s = 0; s < _sectorKeys.size(); s++) {
    char line[40];
    int at = snprintf(line, sizeof(line), "%02u", (unsigned)s);
    for (int k = 0; k < 2; k++) {
      const byte *key = _sectorKeys[s].key[k];
      if (_sectorKeys[s].known[k])
        at += snprintf(line + at, sizeof(line) - at, " %02X%02X%02X%02X%02X%02X",
                       key[0], key[1], key[2], key[3], key[4], key[5]);
      else
        at += snprintf(line + at, sizeof(line) - at, " ------------");
    }
    report += String(line) + "\n";
  }
  return report;
}

/////////////////////////////////////////////////////////////////////////////////////
// Reading
/////////////////////////////////////////////////////////////////////////////////////

int RFIDInterface::read_uid(int cardBaudRate) {
  if (cardBaudRate == 0) {
    if (!select())
      return TAG_NOT_PRESENT;
    uid = target;
    totalPages = 0;
    format_data();
    release();
    return SUCCESS;
  }

  byte idm[8], pmm[8];
  uint16_t systemCode;
  if (!felica_select(idm, pmm, &systemCode))
    return TAG_NOT_PRESENT;
  // Reuse uid-sak-atqa to save memory
  uid = {};
  uid.size = 8;
  memcpy(uid.uidByte, idm, 8);
  char code[5];
  snprintf(code, sizeof(code), "%04X", systemCode);
  printableUID.picc_type = "FeliCa";
  printableUID.uid = hexToStr(idm, 8);
  printableUID.sak = hexToStr(pmm, 8);
  printableUID.atqa = code;
  printableUID.bcc = "";
  return SUCCESS;
}

int RFIDInterface::read(int cardBaudRate) {
  const int found = read_uid(cardBaudRate);
  if (found != SUCCESS)
    return found;

  strAllPages = "";
  dataPages = 0;
  totalPages = 0;
  displayInfo("Lendo blocos de dados...");

  if (cardBaudRate != 0) {
    pageReadStatus = read_felica();
  } else if (!reselect()) {
    pageReadStatus = TAG_NOT_PRESENT;
  } else if (const int sectors = classicSectors(target.sak)) {
    pageReadStatus = read_classic(sectors);
  } else if (target.sak == 0x00) {
    pageReadStatus = read_ultralight();
  } else {
    pageReadStatus = NOT_IMPLEMENTED;
  }
  if (cardBaudRate == 0) {
    format_data(); // now the page count tells the exact model
    release();
  }

  pageReadSuccess = pageReadStatus == SUCCESS;
  willyLogger.logNFC(printableUID.uid.c_str(), printableUID.picc_type.c_str(),
                     pageReadSuccess);
  return SUCCESS;
}

void RFIDInterface::add_page(int page, const byte *data, int size) {
  strAllPages += "Page " + String(page) + ": " + hexToStr((uint8_t *)data, size) + "\n";
  dataPages++;
}

int RFIDInterface::read_classic(int sectors) {
  reset_keys(sectors);
  totalPages = firstBlock(sectors - 1) + sectorSize(sectors - 1);
  strAllPages.reserve(totalPages * 59);

  int status = SUCCESS;
  for (int s = 0; s < sectors; s++) {
    progressHandler(s + 1, sectors, "Lendo setores");
    if (check(EscPress))
      return CANCELLED;

    const int first = firstBlock(s);
    const int size = sectorSize(s);
    byte data[16][16];
    bool done[16] = {};
    int missing = size;

    for (bool useKeyB : {false, true}) {
      // Key B is still worth finding for the dump, unless the trailer shows it
      SectorKeys &keys = _sectorKeys[s];
      if (useKeyB && done[size - 1] && keys.known[0] && !keys.known[1] &&
          keyBReadable(data[size - 1])) {
        memcpy(keys.key[1], data[size - 1] + 10, 6);
        keys.known[1] = true;
      }
      if (useKeyB && !missing && keys.known[1])
        break;
      if (!open_sector(s, useKeyB))
        continue;
      for (int b = 0; b < size; b++) {
        if (done[b])
          continue;
        if (read_16(first + b, data[b])) {
          done[b] = true;
          missing--;
        } else if (!reselect() || !open_sector(s, useKeyB)) {
          break;
        }
      }
    }

    // The tag never returns key A, and hides key B most of the time
    const SectorKeys &keys = _sectorKeys[s];
    if (done[size - 1]) {
      if (keys.known[0])
        memcpy(data[size - 1], keys.key[0], 6);
      if (keys.known[1])
        memcpy(data[size - 1] + 10, keys.key[1], 6);
    }
    for (int b = 0; b < size; b++)
      if (done[b])
        add_page(first + b, data[b], 16);

    if (missing) {
      if (!reselect())
        return TAG_NOT_PRESENT;
      status = keys.known[0] || keys.known[1] ? FAILURE : TAG_AUTH_ERROR;
    }
  }
  return status;
}

// Counts the pages by looking for the last address the tag accepts. Also
// returns pages 0 to 3. Zero when the tag left.
int RFIDInterface::probe_pages(byte *firstPages) {
  if (!read_16(0, firstPages) && !(reselect() && read_16(0, firstPages)))
    return 0;
  int last = 3;
  int beyond = 231; // one past the biggest chip, NTAG216
  while (beyond - last > 1) {
    const int page = (last + beyond) / 2;
    byte data[16];
    if (read_16(page, data)) {
      last = page;
      continue;
    }
    if (!reselect())
      return 0;
    if (read_16(page, data)) { // a weak field, not the end of the memory
      last = page;
      continue;
    }
    beyond = page;
    if (!reselect())
      return 0;
  }
  return last + 1;
}

int RFIDInterface::read_ultralight() {
  byte data[16];
  const int pages = probe_pages(data);
  if (!pages)
    return TAG_NOT_PRESENT;
  totalPages = pages;
  strAllPages.reserve(pages * 23);

  // The capability container tells the size even if part is password protected
  if (data[12] == 0xE1) {
    const int expected = data[14] == 0x3E ? 135 : data[14] == 0x6D ? 231 : 0;
    if (expected > pages)
      totalPages = expected;
  }

  for (int page = 0; page < pages; page += 4) {
    if (!read_16(page, data) && !(reselect() && read_16(page, data)))
      return FAILURE;
    for (int i = 0; i < 4 && page + i < pages; i++)
      add_page(page + i, data + i * 4, 4);
  }
  return pages < totalPages ? FAILURE : SUCCESS;
}

int RFIDInterface::read_felica() {
  totalPages = FELICA_BLOCKS;
  for (int block = 0; block < FELICA_BLOCKS; block++) {
    byte data[16];
    if (felica_read(block, data))
      add_page(block, data, 16);
  }
  return dataPages == totalPages ? SUCCESS : FAILURE;
}

String RFIDInterface::ndef_text() const {
  const int sectors = classicSectors(uid.sak);
  std::string memory;
  int next = 4;
  for_each_page(strAllPages, [&](int page, const byte *data, int size) {
    if (page < 4 || (sectors && isTrailer(page)))
      return true;
    while (sectors && isTrailer(next))
      next++;
    if (page != next) // a hole: what comes after it does not line up
      return false;
    memory.append((const char *)data, size);
    next++;
    return true;
  });
  return ndefText((const uint8_t *)memory.data(), memory.size()).c_str();
}

/////////////////////////////////////////////////////////////////////////////////////
// Writing. Every write is read back: the modules report success on a refusal.
/////////////////////////////////////////////////////////////////////////////////////

int RFIDInterface::write_classic(int block, const byte *data) {
  const int sector = sectorOf(block);
  bool opened = false;
  byte current[16];
  for (bool useKeyB : {false, true}) {
    if (!open_sector(sector, useKeyB))
      continue;
    opened = true;
    if (read_16(block, current) && memcmp(current, data, 16) == 0)
      return SUCCESS;
    if (!reselect())
      return TAG_NOT_PRESENT;
    if (open_sector(sector, useKeyB) && write_block(block, data) &&
        read_16(block, current) && memcmp(current, data, 16) == 0)
      return SUCCESS;
    if (!reselect())
      return TAG_NOT_PRESENT;
  }
  return opened ? FAILURE : TAG_AUTH_ERROR;
}

int RFIDInterface::write_trailer(int sector, const byte *data) {
  const byte first = firstBlock(sector);
  const byte trailer = first + sectorSize(sector) - 1;
  auto matches = [&]() {
    byte current[16];
    if (!try_key(first, false, data))
      return false;
    if (!read_16(trailer, current)) {
      reselect();
      return false;
    }
    if (memcmp(current + 6, data + 6, 4) != 0)
      return false;
    return keyBReadable(data) ? memcmp(current + 10, data + 10, 6) == 0
                              : try_key(first, true, data + 10);
  };

  bool opened = false;
  bool done = matches();
  for (bool useKeyB : {false, true}) {
    if (done || !open_sector(sector, useKeyB))
      continue;
    opened = true;
    write_block(trailer, data);
    if (!reselect())
      return TAG_NOT_PRESENT;
    done = matches();
  }
  if (!done)
    return opened ? FAILURE : TAG_AUTH_ERROR;
  SectorKeys &keys = _sectorKeys[sector];
  memcpy(keys.key[0], data, 6);
  memcpy(keys.key[1], data + 10, 6);
  keys.known[0] = keys.known[1] = true;
  return SUCCESS;
}

int RFIDInterface::write_ultralight(int page, const byte *data) {
  byte current[16];
  for (int attempt = 0; attempt < 2; attempt++) {
    if (write_page(page, data) && read_16(page, current) &&
        memcmp(current, data, 4) == 0)
      return SUCCESS;
    if (!reselect())
      return TAG_NOT_PRESENT;
  }
  return FAILURE;
}

int RFIDInterface::write(int cardBaudRate) {
  if (strAllPages.isEmpty())
    return FAILURE;

  int status = SUCCESS;
  int written = 0;
  int seen = 0;
  const int total = dataPages > 0 ? dataPages : 1;

  if (cardBaudRate != 0) {
    byte idm[8], pmm[8];
    uint16_t systemCode;
    if (!felica_select(idm, pmm, &systemCode))
      return TAG_NOT_PRESENT;
    for_each_page(strAllPages, [&](int block, const byte *data, int size) {
      progressHandler(++seen, total, "Gravando dados");
      byte current[16];
      if (size != 16 || block >= FELICA_BLOCKS || !felica_write(block, data) ||
          !felica_read(block, current) || memcmp(current, data, 16) != 0)
        status = FAILURE;
      written++;
      return status == SUCCESS;
    });
    return written ? status : FAILURE;
  }

  if (!select())
    return TAG_NOT_PRESENT;
  if (target.sak != uid.sak) {
    release();
    return TAG_NOT_MATCH;
  }

  const int sectors = classicSectors(target.sak);
  int lastPage = 0;
  if (sectors) {
    reset_keys(sectors);
    lastPage = firstBlock(sectors - 1) + sectorSize(sectors - 1);
  } else if (target.sak == 0x00) {
    byte data[16];
    const int pages = probe_pages(data);
    if (!pages)
      return TAG_NOT_PRESENT;
    lastPage = userEnd(pages, data + 12);
  } else {
    release();
    return NOT_IMPLEMENTED;
  }
  byte cc[16] = {};
  for_each_page(strAllPages, [&](int page, const byte *data, int size) {
    if (page == 3)
      memcpy(cc, data, size);
    return page < 3;
  });
  const int sourceEnd = sectors ? lastPage : userEnd(totalPages, cc);

  for_each_page(strAllPages, [&](int page, const byte *data, int size) {
    progressHandler(++seen, total, "Gravando dados");
    // UID, keys, lock bits and configuration are not data
    if (sectors ? page == 0 || isTrailer(page) : page < 4 || page >= sourceEnd)
      return true;
    if (size != (sectors ? 16 : 4)) {
      status = FAILURE;
    } else if (page >= lastPage) {
      // Blank pages that do not fit are not a loss
      for (int i = 0; i < size; i++)
        if (data[i])
          status = TAG_TOO_SMALL;
    } else {
      status = sectors ? write_classic(page, data) : write_ultralight(page, data);
      written++;
    }
    if (check(EscPress))
      status = CANCELLED;
    return status == SUCCESS;
  });
  release();
  return status == SUCCESS && !written ? FAILURE : status;
}

int RFIDInterface::write_keys() {
  if (!select())
    return TAG_NOT_PRESENT;
  const int sectors = classicSectors(target.sak);
  if (!sectors || target.sak != uid.sak) {
    release();
    return sectors ? TAG_NOT_MATCH : NOT_IMPLEMENTED;
  }
  reset_keys(sectors);

  int status = SUCCESS;
  int written = 0;
  for_each_page(strAllPages, [&](int page, const byte *data, int size) {
    if (size != 16 || !isTrailer(page) || sectorOf(page) >= sectors ||
        !trailerComplete(data))
      return true;
    progressHandler(sectorOf(page) + 1, sectors, "Gravando chaves");
    status = write_trailer(sectorOf(page), data);
    written += status == SUCCESS;
    return status == SUCCESS;
  });
  release();
  return status == SUCCESS && written < sectors ? TAG_AUTH_ERROR : status;
}

bool RFIDInterface::tag_in_field() {
  const bool found = select();
  release();
  return found;
}

int RFIDInterface::erase() {
  if (!select())
    return TAG_NOT_PRESENT;

  int status = SUCCESS;
  const byte zeros[16] = {};
  if (const int sectors = classicSectors(target.sak)) {
    reset_keys(sectors);
    const int blocks = firstBlock(sectors - 1) + sectorSize(sectors - 1);
    for (int block = 1; block < blocks; block++) {
      progressHandler(block, blocks - 1, "Apagando");
      if (isTrailer(block))
        continue;
      const int result = check(EscPress) ? CANCELLED : write_classic(block, zeros);
      if (result != SUCCESS)
        status = result;
      if (result == TAG_NOT_PRESENT || result == CANCELLED)
        break;
      if (result == TAG_AUTH_ERROR) // the rest of this sector is locked too
        block = firstBlock(sectorOf(block)) + sectorSize(sectorOf(block)) - 1;
    }
  } else if (target.sak == 0x00) {
    byte data[16] = {};
    const int pages = probe_pages(data);
    const int end = userEnd(pages, data + 12);
    if (!end)
      return TAG_NOT_PRESENT;
    const byte emptyNdef[4] = {0x03, 0x00, 0xFE, 0x00};
    for (int page = 4; page < end && status == SUCCESS; page++) {
      progressHandler(page, end - 1, "Apagando");
      status = write_ultralight(page, page == 4 ? emptyNdef : zeros);
    }
  } else {
    status = NOT_IMPLEMENTED;
  }
  release();
  return status;
}

int RFIDInterface::write_ndef() {
  if (!select())
    return TAG_NOT_PRESENT;
  if (target.sak != 0x00) {
    release();
    return TAG_NOT_MATCH;
  }
  byte data[16] = {};
  const int pages = probe_pages(data);
  const int end = userEnd(pages, data + 12);
  if (!end)
    return TAG_NOT_PRESENT;

  byte message[sizeof(ndefMessage.payload) + 12] = {
      ndefMessage.begin, ndefMessage.messageSize, ndefMessage.header,
      ndefMessage.tnf,   ndefMessage.payloadSize, ndefMessage.payloadType};
  const size_t content = ndefMessage.payloadSize + ndefMessage.tnf - 1;
  if (content > sizeof(ndefMessage.payload)) {
    release();
    return FAILURE;
  }
  memcpy(message + 6, ndefMessage.payload, content);
  const int size = content + 7;
  message[size - 1] = ndefMessage.end;

  int status = size > (end - 4) * 4 ? TAG_TOO_SMALL : SUCCESS;
  for (int i = 0; i < size && status == SUCCESS; i += 4)
    status = write_ultralight(4 + i / 4, message + i);
  release();
  return status;
}

int RFIDInterface::clone() {
  if (!select())
    return TAG_NOT_PRESENT;
  const int sectors = classicSectors(target.sak);
  if (!sectors) {
    release();
    return NOT_IMPLEMENTED;
  }
  if (target.sak != uid.sak || target.size != uid.size) {
    release();
    return TAG_NOT_MATCH;
  }
  if (same_uid(target, uid)) {
    release();
    return SUCCESS;
  }

  // Block 0 of the dump when there is one, only the UID otherwise
  byte block0[16] = {};
  bool fromDump = false;
  for_each_page(strAllPages, [&](int page, const byte *data, int size) {
    fromDump = page == 0 && size == 16;
    if (fromDump)
      memcpy(block0, data, 16);
    return false;
  });
  memcpy(block0, uid.uidByte, uid.size);
  if (uid.size == 4) {
    block0[4] = uid.uidByte[0] ^ uid.uidByte[1] ^ uid.uidByte[2] ^ uid.uidByte[3];
    if (!fromDump) {
      block0[5] = uid.sak;
      block0[6] = uid.atqaByte[1];
      block0[7] = uid.atqaByte[0];
    }
  }

  auto cloned = [&]() {
    for (int i = 0; i < 4; i++) {
      if (select())
        return same_uid(target, uid);
      delay(5);
    }
    return false;
  };

  const Uid original = target;
  bool done = false;
  if (open_backdoor()) {
    write_block(0, block0);
    done = cloned();
  }
  if (!done) { // cards that take a normal write to block 0
    target = original;
    for (bool useKeyB : {false, true}) {
      if (done || !reselect())
        break;
      reset_keys(sectors);
      if (open_sector(0, useKeyB)) {
        write_block(0, block0);
        done = cloned();
        if (!done)
          target = original;
      }
    }
  }
  release();
  return done ? SUCCESS : FAILURE;
}

/////////////////////////////////////////////////////////////////////////////////////
// Files
/////////////////////////////////////////////////////////////////////////////////////

int RFIDInterface::load() {
  FS *fs;
  if (!getFsStorage(fs))
    return FAILURE;
  const String path = loopSD(*fs, true, "RFID|NFC", RFID_FOLDER);
  return path.isEmpty() ? CANCELLED : load_from(path);
}

int RFIDInterface::load_from(const String &path) {
  FS *fs;
  if (!getFsStorage(fs))
    return FAILURE;
  File file = fs->open(path, FILE_READ);
  if (!file || file.isDirectory())
    return FAILURE;

  uid = {};
  printableUID = {};
  strAllPages = "";
  dataPages = 0;
  totalPages = 0;
  bool flipper = false;
  bool partial = false;
  int highestPage = -1;

  while (file.available()) {
    String line = file.readStringUntil('\n');
    line.trim();
    String value = line.substring(line.indexOf(":") + 1);
    value.trim();
    if (line.startsWith("Filetype:")) {
      flipper = value.startsWith("Flipper");
    } else if (line.startsWith("Device type:")) {
      printableUID.picc_type = value;
    } else if (line.startsWith("UID:")) {
      printableUID.uid = value;
    } else if (line.startsWith("SAK:") || line.startsWith("Manufacture id:")) {
      printableUID.sak = value;
    } else if (line.startsWith("ATQA:")) {
      printableUID.atqa = value;
    } else if (line.startsWith("Pages total:") ||
               line.startsWith("Blocks total:")) {
      totalPages = value.toInt();
    } else if (line.startsWith("Pages read:") ||
               line.startsWith("Blocks read:")) {
      // Willy only writes this line for a partial dump, or for FeliCa
      partial = flipper || line.startsWith("Blocks")
                    ? value.toInt() < totalPages
                    : true;
    } else if (line.startsWith("Page ") || line.startsWith("Block ")) {
      int page;
      byte data[16];
      const int size = parse_page(line, page, data);
      if (size == 4 || size == 16) {
        add_page(page, data, size);
        highestPage = max(highestPage, page);
      } else {
        partial = true; // Flipper writes ?? for what it could not read
      }
    }
  }
  file.close();

  if (!parse_data())
    return FAILURE;
  if (const int sectors = classicSectors(uid.sak))
    totalPages = firstBlock(sectors - 1) + sectorSize(sectors - 1);
  else if (totalPages <= highestPage)
    totalPages = highestPage + 1;
  pageReadSuccess = !partial && dataPages > 0 && dataPages >= totalPages;
  pageReadStatus = pageReadSuccess ? SUCCESS : FAILURE;
  return SUCCESS;
}

int RFIDInterface::save(String filename) {
  FS *fs;
  if (filename.isEmpty() || !getFsStorage(fs))
    return FAILURE;
  if (!fs->exists(RFID_FOLDER))
    fs->mkdir(RFID_FOLDER);

  const String base = String(RFID_FOLDER "/") + filename;
  lastSavedPath = base + ".rfid";
  for (int i = 1; fs->exists(lastSavedPath); i++)
    lastSavedPath = base + "_" + String(i) + ".rfid";

  String header = "Filetype: Willy RFID File\nVersion 1\nDevice type: " +
                  printableUID.picc_type +
                  "\n# UID, ATQA and SAK are common for all formats\nUID: " +
                  printableUID.uid + "\n";
  if (printableUID.picc_type == "FeliCa") {
    header += "Manufacture id: " + printableUID.sak + "\nATQA: " +
              printableUID.atqa + "\nBlocks total: " + String(totalPages) +
              "\nBlocks read: " + String(dataPages) + "\n";
  } else {
    header += "SAK: " + printableUID.sak + "\nATQA: " + printableUID.atqa +
              "\n# Memory dump\nPages total: " + String(totalPages) + "\n";
    if (!pageReadSuccess)
      header += "Pages read: " + String(dataPages) + "\n";
  }

  File file = fs->open(lastSavedPath, FILE_WRITE);
  if (!file)
    return FAILURE;
  const bool complete = file.print(header) == header.length() &&
                        file.print(strAllPages) == strAllPages.length();
  file.close();
  if (!complete) // card full or removed: a cut dump is worse than none
    fs->remove(lastSavedPath);
  return complete ? SUCCESS : FAILURE;
}

/////////////////////////////////////////////////////////////////////////////////////
// Converters
/////////////////////////////////////////////////////////////////////////////////////

void RFIDInterface::format_data() {
  const char *model = uid.sak == 0x00 ? ultralightName(totalPages) : nullptr;
  printableUID.picc_type = model ? String(model) : type_name(uid.sak);
  printableUID.sak = hexToStr(&uid.sak, 1);
  printableUID.uid = hexToStr(uid.uidByte, uid.size);
  printableUID.atqa = hexToStr(uid.atqaByte, 2);
  byte bcc = 0;
  for (int i = 0; i < uid.size; i++)
    bcc ^= uid.uidByte[i];
  printableUID.bcc = hexToStr(&bcc, 1);
}

// Text read from a file to bytes. False when the file is not a tag.
bool RFIDInterface::parse_data() {
  const int size = parse_hex(printableUID.uid, uid.uidByte, sizeof(uid.uidByte));
  if (printableUID.picc_type == "FeliCa") {
    uid.size = 8;
    uid.sak = 0xFF; // no SAK in FeliCa: never mistake it for an Ultralight
    return size == 8;
  }
  if (size != 4 && size != 7 && size != 10)
    return false;
  uid.size = size;
  return parse_hex(printableUID.sak, &uid.sak, 1) == 1 &&
         (parse_hex(printableUID.atqa, uid.atqaByte, 2) == 2 ||
          printableUID.atqa.isEmpty());
}
