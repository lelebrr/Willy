/**
 * @file RFID2.cpp
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Read and Write RFID tags using RFID2 module from M5Stack
 * @version 0.2
 * @date 2024-08-19
 */

#include "RFID2.h"
#include "core/advanced_logger.h"
#include "core/i2c_finder.h"
#include <MFRC522DriverI2C.h>
#include <MFRC522DriverSPI.h>
#include <MFRC522Hack.h>

#define RFID2_I2C_ADDRESS 0x28

RFID2::RFID2(bool use_i2c) : _use_i2c(use_i2c) {
  if (use_i2c)
    _driver =
        new MFRC522DriverI2C{RFID2_I2C_ADDRESS, willyConfigPins.i2c_bus.sda,
                             willyConfigPins.i2c_bus.scl};
  else
    _driver =
        new MFRC522DriverSPI{ss_pin, SPI_SCK_PIN, SPI_MISO_PIN, SPI_MOSI_PIN};
  mfrc522.SetDriver(*_driver);
}

RFID2::~RFID2() { delete _driver; }

bool RFID2::begin() {
  const bool on_bus = _use_i2c && check_i2c_address(RFID2_I2C_ADDRESS);

  mfrc522.PCD_Init();
  const bool found = on_bus || mfrc522.PCD_GetVersion() !=
                                   MFRC522::PCD_Version::Version_Unknown;
  AdvancedLogger::log(LogModule::RFID, found ? LogLevel::INFO : LogLevel::ERROR,
                      found ? "RC522 iniciado" : "RC522 nao respondeu");
  return found;
}

bool RFID2::select() {
  mfrc522.PCD_StopCrypto1();
  byte atqa[2];
  byte size = sizeof(atqa);
  // Wake up, and not request, so a halted tag answers too
  const auto status = mfrc522.PICC_WakeupA(atqa, &size);
  if ((status != MFRC522::StatusCode::STATUS_OK &&
       status != MFRC522::StatusCode::STATUS_COLLISION) ||
      !mfrc522.PICC_ReadCardSerial())
    return false;

  const auto &tag = mfrc522.uid;
  if (tag.size == 0 || tag.size > sizeof(target.uidByte))
    return false;
  target.size = tag.size;
  target.sak = tag.sak;
  memcpy(target.uidByte, tag.uidByte, tag.size);
  target.atqaByte[0] = atqa[1]; // it comes least significant byte first
  target.atqaByte[1] = atqa[0];
  return true;
}

void RFID2::release() {
  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}

String RFID2::type_name(byte sak) {
  return mfrc522.PICC_GetTypeName(mfrc522.PICC_GetType(sak));
}

bool RFID2::authenticate(byte block, bool useKeyB, const byte *key) {
  MFRC522::MIFARE_Key mifareKey;
  memcpy(mifareKey.keyByte, key, 6);
  return mfrc522.PCD_Authenticate(
             useKeyB ? MFRC522::PICC_Command::PICC_CMD_MF_AUTH_KEY_B
                     : MFRC522::PICC_Command::PICC_CMD_MF_AUTH_KEY_A,
             block, &mifareKey,
             &mfrc522.uid) == MFRC522::StatusCode::STATUS_OK;
}

bool RFID2::read_16(byte address, byte *data) {
  byte buffer[18]; // 16 + CRC
  byte size = sizeof(buffer);
  if (mfrc522.MIFARE_Read(address, buffer, &size) !=
      MFRC522::StatusCode::STATUS_OK)
    return false;
  memcpy(data, buffer, 16);
  return true;
}

bool RFID2::write_block(byte block, const byte *data) {
  return mfrc522.MIFARE_Write(block, const_cast<byte *>(data), 16) ==
         MFRC522::StatusCode::STATUS_OK;
}

bool RFID2::write_page(byte page, const byte *data) {
  return mfrc522.MIFARE_Ultralight_Write(page, const_cast<byte *>(data), 4) ==
         MFRC522::StatusCode::STATUS_OK;
}

bool RFID2::open_backdoor() {
  return MFRC522Hack(mfrc522, false).MIFARE_OpenUidBackdoor();
}
