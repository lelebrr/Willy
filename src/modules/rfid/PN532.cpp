/**
 * @file PN532.cpp
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Read and Write RFID tags using PN532 module
 * @version 0.2
 * @date 2024-08-19
 */

#include "PN532.h"
#include "core/advanced_logger.h"

#ifndef GPIO_NUM_25
#define GPIO_NUM_25 25
#endif

PN532::PN532(CONNECTION_TYPE connection_type)
    : _connection_type(connection_type) {
  if (connection_type == CONNECTION_TYPE::I2C)
    nfc.setInterface(willyConfigPins.i2c_bus.sda, willyConfigPins.i2c_bus.scl);
#ifdef M5STICK
  else if (connection_type == CONNECTION_TYPE::I2C_SPI)
    nfc.setInterface(GPIO_NUM_26, GPIO_NUM_25);
#endif
  else
    nfc.setInterface(SPI_SCK_PIN, SPI_MISO_PIN, SPI_MOSI_PIN, SPI_SS_PIN);
}

bool PN532::begin() {
#ifdef M5STICK
  if (_connection_type == CONNECTION_TYPE::I2C_SPI)
    Wire.begin(GPIO_NUM_26, GPIO_NUM_25);
#endif
  if (_connection_type == CONNECTION_TYPE::I2C)
    Wire.begin(willyConfigPins.i2c_bus.sda, willyConfigPins.i2c_bus.scl);

  nfc.begin();
  // The first command after power up can be lost while the chip wakes up
  uint32_t version = 0;
  for (int i = 0; i < 3 && !version; i++)
    version = nfc.getFirmwareVersion();

  AdvancedLogger::log(LogModule::RFID,
                      version ? LogLevel::INFO : LogLevel::ERROR,
                      version ? "PN532 firmware 0x" + String(version, HEX)
                              : String("PN532 nao respondeu"));
  return version && nfc.SAMConfig();
}

bool PN532::select() {
  if (!nfc.startPassiveTargetIDDetection() ||
      !nfc.readDetectedPassiveTargetID())
    return false;
  const auto &tag = nfc.targetUid;
  if (tag.size == 0 || tag.size > sizeof(target.uidByte))
    return false;
  target.size = tag.size;
  target.sak = tag.sak;
  memcpy(target.uidByte, tag.uidByte, tag.size);
  memcpy(target.atqaByte, tag.atqaByte, 2);
  return true;
}

bool PN532::authenticate(byte block, bool useKeyB, const byte *key) {
  // MIFARE Classic authenticates with 4 bytes, the last ones of a longer UID
  return nfc.mifareclassic_AuthenticateBlock(target.uidByte + target.size - 4,
                                             4, block, useKeyB,
                                             const_cast<byte *>(key));
}

bool PN532::read_16(byte address, byte *data) {
  return nfc.mifareclassic_ReadDataBlock(address, data);
}

bool PN532::write_block(byte block, const byte *data) {
  return nfc.mifareclassic_WriteDataBlock(block, const_cast<byte *>(data));
}

bool PN532::write_page(byte page, const byte *data) {
  return nfc.ntag2xx_WritePage(page, const_cast<byte *>(data));
}

bool PN532::felica_select(byte *idm, byte *pmm, uint16_t *systemCode) {
  if (nfc.felica_Polling(0xFFFF, 0x01, idm, pmm, systemCode) != 1)
    return false;
  memcpy(_idm, idm, 8);
  return true;
}

bool PN532::felica_read(byte block, byte *data) {
  const uint16_t service[1] = {0x000B}; // random service, read only
  const uint16_t blocks[1] = {(uint16_t)(0x8000 | block)};
  uint8_t result[1][16];
  if (nfc.felica_ReadWithoutEncryption(1, service, 1, blocks, result) != 1)
    return false;
  memcpy(data, result[0], 16);
  return true;
}

bool PN532::felica_write(byte block, const byte *data) {
  // felica_WriteWithoutEncryption() of the library builds a broken packet
  // (skips cmd[9] and writes past the end), so the command is made here
  byte cmd[31] = {0x08};
  memcpy(cmd + 1, _idm, 8);
  const byte request[] = {1, 0x09, 0x00, 1, 0x80, block}; // service 0x0009
  memcpy(cmd + 9, request, sizeof(request));
  memcpy(cmd + 15, data, 16);
  return nfc.felica_SendCommand(cmd, sizeof(cmd), 11) == 1;
}
