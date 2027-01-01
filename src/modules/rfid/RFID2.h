/**
 * @file RFID2.h
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Read and Write RFID tags using RFID2 module from M5Stack
 * @version 0.2
 * @date 2024-08-19
 */

#ifndef __WILLY_RFID2_H__
#define __WILLY_RFID2_H__

#include "RFIDInterface.h"
#include <MFRC522Driver.h>
#include <MFRC522DriverPinSimple.h>
#include <MFRC522v2.h>

class RFID2 : public RFIDInterface {
public:
  MFRC522 mfrc522;

  RFID2(bool use_i2c = true);
  ~RFID2();

  bool begin() override;

protected:
  bool select() override;
  void release() override;
  String type_name(byte sak) override;
  bool authenticate(byte block, bool useKeyB, const byte *key) override;
  bool read_16(byte address, byte *data) override;
  bool write_block(byte block, const byte *data) override;
  bool write_page(byte page, const byte *data) override;
  bool open_backdoor() override;

private:
  bool _use_i2c;
  MFRC522Driver *_driver;
  MFRC522DriverPinSimple ss_pin = MFRC522DriverPinSimple(SPI_SS_PIN);
};

#endif
