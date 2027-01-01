/**
 * @file PN532.h
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Read and Write RFID tags using PN532 module
 * @version 0.2
 * @date 2024-08-19
 */

#ifndef __WILLY_PN532_H__
#define __WILLY_PN532_H__

#include "RFIDInterface.h"
#include <Adafruit_PN532.h>

class PN532 : public RFIDInterface {
public:
  enum CONNECTION_TYPE { I2C = 1, I2C_SPI = 2, SPI = 3 };

// Devices such as T-Embed CC1101 uses an embedded PN532 that needs the IRQ and
// RST pins to work If using other device that uses, set -DPN532_IRQ=pin_num and
// -DPN532_RF_REST=pin_num to platformio.ini of this particular device, should
// not be used in other devices on I2C mode
#if defined(PN532_IRQ) && defined(PN532_RF_REST)
  Adafruit_PN532 nfc = Adafruit_PN532(PN532_IRQ, PN532_RF_REST);
#else
  Adafruit_PN532 nfc = Adafruit_PN532(100); // Default I2C address
#endif

  PN532(CONNECTION_TYPE connection_type = I2C);

  bool begin() override;

protected:
  bool select() override;
  String type_name(byte sak) override { return nfc.PICC_GetTypeName(sak); }
  bool authenticate(byte block, bool useKeyB, const byte *key) override;
  bool read_16(byte address, byte *data) override;
  bool write_block(byte block, const byte *data) override;
  bool write_page(byte page, const byte *data) override;
  bool open_backdoor() override { return nfc.UnlockBackdoor(); }

  bool felica_select(byte *idm, byte *pmm, uint16_t *systemCode) override;
  bool felica_read(byte block, byte *data) override;
  bool felica_write(byte block, const byte *data) override;

private:
  CONNECTION_TYPE _connection_type;
  byte _idm[8] = {};
};

#endif
