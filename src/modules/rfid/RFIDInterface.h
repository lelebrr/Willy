/**
 * @file RFIDInterface.h
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Interface for RFID modules
 * @version 0.2
 * @date 2024-08-19
 *
 * Everything that is about the tag (memory map, keys, files, NDEF) lives here,
 * once. Each module only implements the radio primitives at the end.
 */

#ifndef __RFID_INTERFACE_H__
#define __RFID_INTERFACE_H__

#include <globals.h>
#include <vector>

class RFIDInterface {
public:
  typedef struct {
    byte size;
    byte uidByte[10];
    byte sak;
    byte atqaByte[2]; // most significant byte first
  } Uid;

  typedef struct {
    String uid;
    String bcc;
    String sak;
    String atqa;
    String picc_type;
  } PrintableUID;

  typedef struct {
    byte begin = 0x03;
    byte messageSize;
    byte header = 0xD1;
    byte tnf = 0x01; // type length
    byte payloadSize;
    byte payloadType;
    byte payload[180]; // starts with the rest of the type when it is longer
    byte end = 0xFE;
  } NdefMessage;

  enum ReturnCode {
    SUCCESS = 0,
    FAILURE = 1,
    TAG_NOT_PRESENT = 2,
    TAG_NOT_MATCH = 3,
    TAG_AUTH_ERROR = 4,
    NOT_IMPLEMENTED = 5,
    TAG_TOO_SMALL = 6,
    CANCELLED = 7,
  };

  enum NDEF_Payload_Type { NDEF_TEXT = 0x54, NDEF_URI = 0x55 };

  Uid uid = {};
  PrintableUID printableUID;
  NdefMessage ndefMessage;
  String strAllPages = "";
  int totalPages = 0; // pages/blocks the tag has
  int dataPages = 0;  // pages/blocks in strAllPages
  bool pageReadSuccess = false;
  int pageReadStatus = FAILURE;
  String lastSavedPath = ""; // full path set by save() so callers know the real name after collision rename

  virtual ~RFIDInterface() {} // Virtual destructor

  /////////////////////////////////////////////////////////////////////////////////////
  // Life Cycle
  /////////////////////////////////////////////////////////////////////////////////////
  virtual bool begin() = 0;

  /////////////////////////////////////////////////////////////////////////////////////
  // Operations
  /////////////////////////////////////////////////////////////////////////////////////
  int read(int cardBaudRate = 0); // cardBaudRate = 0 means MIFARE, 1 means FeliCa
  int read_uid(int cardBaudRate = 0); // identification only, no memory dump
  int clone();
  int erase();
  int write(int cardBaudRate = 0);
  int write_keys(); // keys and access bits of the dump, always after write()
  int write_ndef();
  int load();
  int load_from(const String &path); // Willy .rfid or Flipper .nfc
  int save(String filename);

  // Any tag in reach, without touching the loaded one
  bool tag_in_field();

  // Searches both keys of every sector; the result is in key_report()
  int find_keys();
  String key_report() const;

  // Readable NDEF records found in the loaded dump, empty when there are none
  String ndef_text() const;

  static String statusMessage(int status);

protected:
  struct SectorKeys {
    byte key[2][6]; // A, B
    bool known[2];
  };

  Uid target = {}; // tag in the field, filled by select()

  /////////////////////////////////////////////////////////////////////////////////////
  // Radio primitives, one implementation per module
  /////////////////////////////////////////////////////////////////////////////////////
  virtual bool select() = 0;
  virtual void release() {}
  virtual String type_name(byte sak) = 0;
  virtual bool authenticate(byte block, bool useKeyB, const byte *key) = 0;
  virtual bool read_16(byte address, byte *data) = 0; // one block or 4 pages
  virtual bool write_block(byte block, const byte *data) = 0;
  virtual bool write_page(byte page, const byte *data) = 0;
  virtual bool open_backdoor() = 0; // "magic" card of the first generation

  // FeliCa, only for the modules that have it
  virtual bool felica_select(byte *idm, byte *pmm, uint16_t *systemCode) { return false; }
  virtual bool felica_read(byte block, byte *data) { return false; }
  virtual bool felica_write(byte block, const byte *data) { return false; }

private:
  int try_dictionary();
  std::vector<SectorKeys> _sectorKeys;
  Uid _keysOwner = {};

  bool reselect();
  void format_data();
  bool parse_data();
  void add_page(int page, const byte *data, int size);

  bool try_key(byte block, bool useKeyB, const byte *key);
  bool open_sector(int sector, bool useKeyB, bool search = true);
  void reset_keys(int sectors);

  int read_classic(int sectors);
  int read_ultralight();
  int read_felica();
  int probe_pages(byte *firstPages);

  int write_classic(int block, const byte *data);
  int write_trailer(int sector, const byte *data);
  int write_ultralight(int page, const byte *data);
};

// Reader for the module chosen in the settings, before begin()
RFIDInterface *newRfidReader();

#endif
