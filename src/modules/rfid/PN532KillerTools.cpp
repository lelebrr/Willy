#ifndef LITE_VERSION
#include "PN532KillerTools.h"
#include "PN532Killer.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/scrollableTextArea.h"
#include "core/sd_functions.h"
#include "core/wifi/wifi_common.h"
#include "driver/uart.h"
#include "globals.h"
#include "hal/willy_gpio_hal.h"
#include "modules/others/audio.h"
#include "soc/gpio_reg.h"
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <WiFiUdp.h>

#if defined(RFID_SERIAL_RX) && defined(RFID_SERIAL_TX)
#define TXD_PIN RFID_SERIAL_TX
#define RXD_PIN RFID_SERIAL_RX
#elif defined(ARDUINO_M5STICK_C_PLUS) || defined(ARDUINO_M5STICK_C_PLUS2)

#define TXD_PIN (GPIO_NUM_25)
#define RXD_PIN (GPIO_NUM_26)
#else
#define TXD_PIN SERIAL_TX
#define RXD_PIN SERIAL_RX
#endif
#define UART_BAUD_RATE 115200

#define UDP_REMOTE_TIMEOUT_MS 60000UL
#define TCP_REMOTE_TIMEOUT_MS 60000UL

extern BLEServer *pServer;
extern BLEService *pService;
extern BLECharacteristic *pTxCharacteristic;
extern BLECharacteristic *pRxCharacteristic;
extern bool bleDataTransferEnabled;
#if __has_include(<NimBLEExtAdvertising.h>)
#define NIMBLE_V2_PLUS 1
#endif
PN532KillerTools::PN532KillerTools() { setup(); }

PN532KillerTools::~PN532KillerTools() {
  _pn532Killer.close();
  disableBleDataTransfer();
}

void PN532KillerTools::setup() {
  // Reset Pin states
  if (willyConfigPins.SDCARD_bus.checkConflict(RXD_PIN) ||
      willyConfigPins.SDCARD_bus.checkConflict(TXD_PIN)) {
    sdcardSPI.end();
  }
  if (willyConfigPins.CC1101_bus.checkConflict(RXD_PIN) ||
      willyConfigPins.CC1101_bus.checkConflict(TXD_PIN) ||
      willyConfigPins.NRF24_bus.checkConflict(RXD_PIN) ||
      willyConfigPins.NRF24_bus.checkConflict(TXD_PIN)) {
    CC_NRF_SPI.end();
  }
  pinMode(RXD_PIN, INPUT);
  pinMode(TXD_PIN, OUTPUT);
  Serial1.begin(UART_BAUD_RATE, SERIAL_8N1, RXD_PIN, TXD_PIN);

  // Display initial screen and prompt user to press OK to check device
  displayInitialScreen();

  return loop();
}

void PN532KillerTools::displayBanner() {
  drawMainBorderWithTitle(_titleName.c_str());
  delay(200);
}

void PN532KillerTools::displayInitialScreen() {
  _titleName = "PN532 UART";
  drawMainBorderWithTitle(_titleName.c_str());

  tft.setTextSize(FP);
  int margin = tftWidth / 16;
  if (margin < 6)
    margin = 6;
  if (margin > 24)
    margin = 24;
  int baseY = tftHeight / 2;

  String line1 = "Conecte PN532/PN532Killer";
  String line2 = "via porta UART.";
  String line3 = "Pressione OK p/ checar tipo.";

  int leftX = (tftWidth - line1.length() * 6 * FP) / 2;
  tft.setCursor(leftX, baseY);
  tft.println(line1);
  tft.setCursor(leftX, baseY + FP * 12);
  tft.println(line2);
  tft.setCursor(leftX, baseY + FP * 24);
  tft.println(line3);

  delay(200);
}

void PN532KillerTools::playDeviceDetectedSound() {
  if (willyConfig.soundEnabled == 0)
    return; // if sound is disabled, do not play sound

#if !defined(LITE_VERSION)
#if defined(BUZZ_PIN)
  // Play two beeps to indicate successful device detection
  _tone(5000, 50);
  delay(100);
  _tone(5000, 50);
#elif defined(HAS_NS4168_SPKR)
  // Try to play a detection sound file, fallback to startup sound if not
  // available
  if (sdcardMounted && SD.exists("/device_detected.wav")) {
    playAudioFile(&SD, "/device_detected.wav");
  } else if (LittleFS.exists("/device_detected.wav")) {
    playAudioFile(&LittleFS, "/device_detected.wav");
  } else {
    // Fallback to startup sound logic
    if (willyConfig.theme.boot_sound) {
      playAudioFile(
          willyConfig.themeFS(),
          willyConfig.getThemeItemImg(willyConfig.theme.paths.boot_sound));
    } else if (sdcardMounted && SD.exists("/boot.wav")) {
      playAudioFile(&SD, "/boot.wav");
    } else if (LittleFS.exists("/boot.wav")) {
      playAudioFile(&LittleFS, "/boot.wav");
    }
  }
#endif
#endif
}

void PN532KillerTools::playUidFoundSound() {
  if (willyConfig.soundEnabled == 0)
    return; // if sound is disabled, do not play sound

#if !defined(LITE_VERSION)
#if defined(BUZZ_PIN)
  // Play a single higher tone to indicate UID found
  _tone(6000, 200);
  _tone(9000, 200);
  _tone(12000, 300);
#elif defined(HAS_NS4168_SPKR)
  // Try to play a UID found sound file, fallback to tone simulation
  if (sdcardMounted && SD.exists("/uid_found.wav")) {
    playAudioFile(&SD, "/uid_found.wav");
  } else if (LittleFS.exists("/uid_found.wav")) {
    playAudioFile(&LittleFS, "/uid_found.wav");
  } else {
    // No specific sound file, play a simple tone pattern
    playTone(800, 100);
    delay(50);
    playTone(1000, 100);
  }
#endif
#endif
}

void PN532KillerTools::resetDevice(bool showInitialScreen) {
  _deviceInitialized = false;
  _pn532Killer.close();

  if (_udpEnabled)
    disableUdpDataTransfer();
  if (_tcpEnabled)
    disableTcpDataTransfer();
  if (bleDataTransferEnabled)
    disableBleDataTransfer();

  Serial1.end();
  delay(100);
  Serial1.flush();
  delay(100);
  Serial1.begin(UART_BAUD_RATE, SERIAL_8N1, RXD_PIN, TXD_PIN);
  delay(100);
  if (showInitialScreen) {
    displayInitialScreen();
  }
}

void PN532KillerTools::hardwareProbe() {
  Serial.println("Attempting PN532 communication...");
  bool ok = _pn532Killer.setNormalMode();
  if (!ok) {
    _titleName = "PN532 UART";
    _isPn532killer = false;
    _initializationFailed = true;
    displayBanner();
    printCenterFootnote("Cheque Conexao PN532/Killer");
    displayError("Falha Wake");
    return;
  }

  _isPn532killer = _pn532Killer.isPn532killer();
  _initializationFailed = false;
  if (_isPn532killer) {
    _titleName = "PN532Killer";
    Serial.println("Detected PN532Killer device");
  } else {
    _titleName = "PN532 UART";
    Serial.println("Detected standard PN532 device");
  }
  setReaderMode();
}

void PN532KillerTools::loop() {
  while (1) {
    if (check(EscPress)) {
      if (_udpEnabled)
        disableUdpDataTransfer();
      if (_tcpEnabled)
        disableTcpDataTransfer();
      return;
    }

    // If device not initialized, wait for user to press OK for hardware
    // detection
    if (!_deviceInitialized) {
      if (check(SelPress)) {
        if (_initializationFailed) {
          failedInitMenu();
        } else {
          displayInfo("Checando dispositivo");
          hardwareProbe();
          if (!_initializationFailed) {
            _deviceInitialized = true;
            playDeviceDetectedSound();
          }
        }
      }
      delay(50); // Small delay to avoid excessive CPU usage
      if (!returnToMenu)
        continue;
    }

    if (_workMode == PN532KillerCmd::WorkMode::Reader) {
      if (check(NextPress)) {
        readTagUid();
      }
    } else if (_workMode == PN532KillerCmd::WorkMode::Emulator) {
      if (check(NextPress)) {
        setEmulatorNextSlot(false, false);
      }
      if (check(PrevPress)) {
        setEmulatorNextSlot(true, false);
      }
    } else if (_workMode == PN532KillerCmd::WorkMode::Sniffer) {
      if (check(NextPress) &&
          _snifferType == PN532KillerCmd::SnifferType::MFKey32v2) {
        setSnifferUid();
      }
    }

    if (check(SelPress)) {
      mainMenu();
    }

    if (_udpEnabled) {
      int packetSize = _udp.parsePacket();
      if (packetSize) {
        if (!_udpHasRemote) {
          _udpRemoteIP = _udp.remoteIP();
          _udpRemotePort = _udp.remotePort();
          _udpHasRemote = true;
          _udpLastPacketMs = millis();
          printCenterFootnote(String("Cliente: ") + _udpRemoteIP.toString());
        } else {
          _udpLastPacketMs = millis();
        }
        uint8_t inbuf[256];
        int len = _udp.read(inbuf, sizeof(inbuf));
        if (len > 0) {
          sendUdpToPn532(inbuf, len);
        }
      } else if (_udpHasRemote) {
        if (millis() - _udpLastPacketMs > UDP_REMOTE_TIMEOUT_MS) {
          _udpHasRemote = false;
          printCenterFootnote("Aguardando cliente UDP...");
        }
      }
    }
    if (_tcpEnabled) {
      if (!_tcpHasClient) {
        WiFiClient newClient = _tcpServer.accept();
        if (newClient) {
          _tcpClient.stop();
          _tcpClient = newClient;
          _tcpHasClient = true;
          _tcpLastPacketMs = millis();
          printCenterFootnote(String("TCP:") +
                              _tcpClient.remoteIP().toString());
          Serial.println("TCP Client connected");
        }
      } else if (!_tcpClient.connected()) {
        _tcpClient.stop();
        _tcpHasClient = false;
        printCenterFootnote("Aguardando cliente TCP...");
        Serial.println("TCP Client disconnected");
      } else {
        while (_tcpClient.connected() && _tcpClient.available()) {
          uint8_t buf[256];
          int r = _tcpClient.read(buf, sizeof(buf));
          if (r > 0) {
            sendTcpToPn532(buf, r);
            _tcpLastPacketMs = millis();
          }
        }
        if (_tcpHasClient &&
            millis() - _tcpLastPacketMs > TCP_REMOTE_TIMEOUT_MS) {
          _tcpClient.stop();
          _tcpHasClient = false;
          printCenterFootnote("Aguardando cliente TCP...");
        }
      }
    }

    if (bleDataTransferEnabled) {
      std::vector<uint8_t> bleDataBuffer;
      while (Serial1.available()) {
        uint8_t data = Serial1.read();
        bleDataBuffer.push_back(data);
      }
      if (!bleDataBuffer.empty()) {
        pTxCharacteristic->setValue(bleDataBuffer.data(), bleDataBuffer.size());
        pTxCharacteristic->notify();
        if (_udpEnabled && _udpHasRemote) {
          _udp.beginPacket(_udpRemoteIP, _udpRemotePort);
          _udp.write(bleDataBuffer.data(), bleDataBuffer.size());
          _udp.endPacket();
          _udpLastPacketMs = millis();
        }
        Serial.print("BLE < ");
        for (size_t i = 0; i < bleDataBuffer.size(); i++) {
          if (bleDataBuffer[i] < 0x10)
            Serial.print("0");
          Serial.print(bleDataBuffer[i], HEX);
          Serial.print(" ");
        }
        Serial.println();
      }
    }
    if (_udpEnabled || _tcpEnabled) {
      drainUartToUdp(true);
    }

    if (returnToMenu) {
      if (_udpEnabled)
        disableUdpDataTransfer();
      if (_tcpEnabled)
        disableTcpDataTransfer();
      returnToMenu = false;
      break;
    }
    vTaskDelay(1);
  }
}

void PN532KillerTools::sendUdpToPn532(const uint8_t *data, int len) {
  if (len <= 0)
    return;

  Serial1.write(data, len);
  _udpLastPacketMs = millis();

  Serial.print("UDP > ");
  for (int i = 0; i < len; ++i) {
    if (data[i] < 0x10)
      Serial.print("0");
    Serial.print(data[i], HEX);
    Serial.print(" ");
  }
  Serial.println();
}

void PN532KillerTools::sendTcpToPn532(const uint8_t *data, int len) {
  if (len <= 0)
    return;
  Serial1.write(data, len);
  _tcpLastPacketMs = millis();
  Serial.print("TCP > ");
  for (int i = 0; i < len; ++i) {
    if (data[i] < 0x10)
      Serial.print("0");
    Serial.print(data[i], HEX);
    Serial.print(" ");
  }
  Serial.println();
}

void PN532KillerTools::drainUartToUdp(bool log) {
  bool anyNet =
      (_udpEnabled && _udpHasRemote) || (_tcpEnabled && _tcpHasClient);
  if (!anyNet)
    return;
  if (!Serial1.available())
    return;
  uint8_t buf[256];
  size_t idx = 0;
  uint32_t gapStart = millis();
  const uint32_t GAP_MS = 8;
  while (millis() - gapStart < GAP_MS && idx < sizeof(buf)) {
    while (Serial1.available() && idx < sizeof(buf)) {
      buf[idx++] = Serial1.read();
      gapStart = millis();
    }
  }
  if (!idx)
    return;
  if (_udpEnabled && _udpHasRemote) {
    _udp.beginPacket(_udpRemoteIP, _udpRemotePort);
    _udp.write(buf, idx);
    _udp.endPacket();
    _udpLastPacketMs = millis();
  }
  if (_tcpEnabled && _tcpHasClient && _tcpClient.connected()) {
    _tcpClient.write(buf, idx);
    _tcpLastPacketMs = millis();
  }
  if (log) {
    Serial.print("NET < ");
    for (size_t i = 0; i < idx; ++i) {
      if (buf[i] < 0x10)
        Serial.print("0");
      Serial.print(buf[i], HEX);
      Serial.print(" ");
    }
    Serial.println();
  }
}

// Entries shared by both menus, up to the network one
void PN532KillerTools::addCommonOptions() {
  options = {{"Leitor", [this]() { readerMenu(); }}};
  if (_isPn532killer) {
    options.push_back({"Emulador", [this]() { emulatorMenu(); }});
    options.push_back({"Sniffer", [this]() { snifferMenu(); }});
  }

  String active;
  if (bleDataTransferEnabled)
    active += "+BLE";
  if (_tcpEnabled)
    active += "+TCP";
  if (_udpEnabled)
    active += "+UDP";
  const String label =
      active.isEmpty() ? "BLE/TCP/UDP" : "Rede (" + active.substring(1) + ")";
  options.push_back({label, [this]() { netMenu(); }});
}

void PN532KillerTools::mainMenu() {
  addCommonOptions();
  options.push_back({"Reiniciar", [this]() { resetDevice(); }});
  options.push_back({"Voltar", [this]() { returnToMenu = true; }});
  loopOptions(options);
}

void PN532KillerTools::failedInitMenu() {
  addCommonOptions();
  options.push_back({"Reiniciar", [this]() {
                       resetDevice(false);
                       displayInfo("Checando dispositivo");
                       hardwareProbe();
                       if (!_initializationFailed) {
                         _deviceInitialized = true;
                         playDeviceDetectedSound();
                       }
                     }});
  options.push_back({"Voltar", [this]() { returnToMenu = true; }});

  // Starts on "Reiniciar", the one before the last
  loopOptions(options, MENU_TYPE_REGULAR, "", options.size() - 2);
}

void PN532KillerTools::netMenu() {
  std::vector<Option> netOptions;
  netOptions.push_back({bleDataTransferEnabled ? "BLE:ON" : "BLE:OFF", [&]() {
                          if (bleDataTransferEnabled)
                            disableBleDataTransfer();
                          else
                            enableBleDataTransfer();
                        }});
  netOptions.push_back({_udpEnabled ? "UDP:ON" : "UDP:OFF", [&]() {
                          if (_udpEnabled)
                            disableUdpDataTransfer();
                          else {
                            if (WiFi.isConnected() ||
                                WiFi.getMode() == WIFI_AP ||
                                WiFi.getMode() == WIFI_AP_STA)
                              enableUdpDataTransfer();
                            else
                              wifiSelectMenu(false);
                          }
                        }});
  netOptions.push_back({_tcpEnabled ? "TCP:ON" : "TCP:OFF", [&]() {
                          if (_tcpEnabled)
                            disableTcpDataTransfer();
                          else {
                            if (WiFi.isConnected() ||
                                WiFi.getMode() == WIFI_AP ||
                                WiFi.getMode() == WIFI_AP_STA)
                              enableTcpDataTransfer();
                            else
                              wifiSelectMenu(true);
                          }
                        }});
  netOptions.push_back({"Voltar", [&]() { mainMenu(); }});
  loopOptions(netOptions);
}
void PN532KillerTools::readerMenu() {
  options = {{"Ler UID", [&]() { readTagUid(); }},
             {"Voltar", [&]() { setReaderMode(); }}};

  loopOptions(options);
}

void PN532KillerTools::emulatorMenu() {
  _pn532Killer.tagIndex = -1;
  options = {{"MFC1K",
              [&]() {
                _tagType = PN532KillerCmd::TagType::MFC1K;
                setEmulatorNextSlot(false, true);
              }},
             {"NTAG",
              [&]() {
                _tagType = PN532KillerCmd::TagType::NTAG;
                setEmulatorNextSlot(false, true);
              }},
             {"ISO15693",
              [&]() {
                _tagType = PN532KillerCmd::TagType::ISO15693;
                setEmulatorNextSlot(false, true);
              }},
             {"Voltar", [&]() { return; }}};

  loopOptions(options);
}

void PN532KillerTools::snifferMenu() {
  options = {{"MFKey32v2",
              [&]() {
                _snifferType = PN532KillerCmd::SnifferType::MFKey32v2;
                setSnifferMode();
              }},
             {"MFKey64",
              [&]() {
                _snifferType = PN532KillerCmd::SnifferType::MFKey64;
                setSnifferMode();
              }},
             {"Voltar", [&]() { return; }}};

  loopOptions(options);
}

void PN532KillerTools::setSnifferMode() {
  _workMode = PN532KillerCmd::WorkMode::Sniffer;
  displayBanner();
  printSubtitle("Modo Sniffer");
  _pn532Killer.setSnifferMode(_snifferType);
  String tagType = "MFC 1K";
  String snifferType = "";
  if (_snifferType == PN532KillerCmd::SnifferType::MFKey32v2) {
    drawMfkey32Icon(tftWidth / 4 - 40, (tftHeight) / 2 - 5);
    snifferType = "MFKey32v2";
    printCenterFootnote("[Prox] define o UID");
  } else {
    drawMfkey64Icon(tftWidth / 4 - 40, (tftHeight) / 2 - 5);
    snifferType = "MFKey64";
  }
  tft.setTextSize(FM);
  tft.setCursor(tftWidth / 2 - 20, tftHeight / 2 + 5);
  tft.print(tagType);
  tft.setCursor(tftWidth / 2 - 20, tftHeight / 2 + FM * 10 + 5);
  tft.print(snifferType);
}

void PN532KillerTools::setSnifferUid() {
  displayInfo("Lendo UID...");
  _pn532Killer.setNormalMode();
  TagTechnology::Iso14aTagInfo hf14aTagInfo = _pn532Killer.hf14aScan();
  if (!hf14aTagInfo.uid.empty()) {
    displaySuccess(String(hf14aTagInfo.uid_hex.c_str()));
    delay(100);
    _pn532Killer.setSnifferUid(hf14aTagInfo.uid_hex);
    setSnifferMode();
    return;
  }
  displayError("Nenhuma tag encontrada");
}

void PN532KillerTools::setReaderMode() {
  displayBanner();
  printSubtitle("Modo Leitor");
  // Regular PN532 does not display ISO15693 text (if not supported)
  drawCreditCard(tftWidth / 4 - 40, (tftHeight) / 2 - 10);
  tft.setTextSize(FM);
  tft.setCursor(tftWidth / 2 - 20, tftHeight / 2);
  tft.print("ISO14443");
  if (_isPn532killer) { // Only enhanced version shows ISO15693 hint
    tft.setCursor(tftWidth / 2 - 20, tftHeight / 2 + FM * 10);
    tft.print("ISO15693");
  }
  printCenterFootnote("[OK] escolhe o modo");
  _pn532Killer.setNormalMode();
}

void PN532KillerTools::readTagUid() {
  _workMode = PN532KillerCmd::WorkMode::Reader;
  _pn532Killer.setNormalMode();
  displayBanner();
  printSubtitle("Leitor de UID");
  printCenterFootnote("Lendo ISO14443...");
  auto hf14aTagInfo = _pn532Killer.hf14aScan();
  bool tagFound = false;
  if (!hf14aTagInfo.uid.empty()) {
    printUid("ISO14443", hf14aTagInfo.uid_hex.c_str());
    tagFound = true;
    playUidFoundSound(); // Play sound when UID is found
  }
  if (_isPn532killer && !tagFound) {
    printCenterFootnote("Lendo ISO15693...");
    auto hf15TagInfo = _pn532Killer.hf15Scan();
    if (!hf15TagInfo.uid.empty()) {
      printUid("ISO15693", hf15TagInfo.uid_hex.c_str());
      tagFound = true;
      playUidFoundSound(); // Play sound when UID is found
    }
  }
  if (tagFound) {
    printCenterFootnote("[Prox] le de novo");
    return;
  }
  displayError("Nenhuma tag encontrada");
}

void PN532KillerTools::printUid(const char *protocol, const char *uid) {
  tft.setTextSize(FM);
  tft.setCursor((tftWidth - strlen(protocol) * 6 * FM) / 2, tftHeight / 2);
  tft.println(protocol);
  tft.setCursor((tftWidth - strlen(uid) * 6 * FM) / 2, tft.getCursorY() + 2);
  tft.println(uid);
  tft.setTextSize(FP);
}

void PN532KillerTools::setEmulatorNextSlot(bool reverse, bool redrawTypeName) {
  _workMode = PN532KillerCmd::WorkMode::Emulator;
  if (reverse) {
    if (_pn532Killer.tagIndex <= 0) {
      _pn532Killer.tagIndex = 7;
    } else {
      _pn532Killer.tagIndex--;
    }
  } else {
    if (_pn532Killer.tagIndex >= 7) {
      _pn532Killer.tagIndex = 0;
    } else {
      _pn532Killer.tagIndex++;
    }
  }
  if (_tagType == PN532KillerCmd::TagType::MFC1K) {
    _pn532Killer.switchEmulatorMifareSlot(_pn532Killer.tagIndex);
  } else if (_tagType == PN532KillerCmd::TagType::NTAG) {
    _pn532Killer.switchEmulatorNtagSlot(_pn532Killer.tagIndex);
  } else if (_tagType == PN532KillerCmd::TagType::ISO15693) {
    _pn532Killer.switchEmulatorIso15693Slot(_pn532Killer.tagIndex);
  } else if (_tagType == PN532KillerCmd::TagType::EM4100) {
    _pn532Killer.switchEmulatorEm4100Slot(_pn532Killer.tagIndex);
  }

  if (redrawTypeName) {
    displayBanner();
    printSubtitle("Modo Emulador");
    drawCreditCard(tftWidth / 4 - 40, (tftHeight) / 2 - 5);
    tft.setTextSize(FM);
    String typeName;
    switch (_tagType) {
    case PN532KillerCmd::TagType::MFC1K:
      typeName = "MFC 1K";
      break;
    case PN532KillerCmd::TagType::NTAG:
      typeName = "NTAG";
      break;
    case PN532KillerCmd::TagType::ISO15693:
      typeName = "ISO15693";
      break;
    case PN532KillerCmd::TagType::EM4100:
      typeName = "EM4100";
      break;
    default:
      typeName = "Desconhecido";
      break;
    }
    tft.setCursor(tftWidth / 2 - 20, tftHeight / 2 + 5);
    tft.print(typeName);
  }

  String slotText = String(_pn532Killer.tagIndex + 1) + "/8";
  int slotLabelX = tftWidth / 2 - 20;
  int slotLabelY = tftHeight / 2 + FM * 10 + 5;
  tft.setTextSize(FM);
  tft.setCursor(slotLabelX, slotLabelY);
  tft.print("Slot: ");
  int slotTextX = tft.getCursorX();
  int slotTextY = slotLabelY;

  tft.fillRect(slotTextX, slotTextY, 40, FM * 10, TFT_BLACK);
  tft.setCursor(slotTextX, slotTextY);
  tft.print(slotText);
}

class RxCharacteristicCallbacks : public NimBLECharacteristicCallbacks {
public:
  void onWrite(NimBLECharacteristic *pCharacteristic,
               NimBLEConnInfo &connInfo) override {
    std::string value = pCharacteristic->getValue();
    if (!value.empty()) {
      Serial1.write((uint8_t *)value.data(), value.length());
    }
    Serial.print("BLE > ");
    for (size_t i = 0; i < value.length(); i++) {
      if ((uint8_t)value[i] < 0x10) {
        Serial.print("0");
      }
      Serial.print((uint8_t)value[i], HEX);
      Serial.print(" ");
    }
    Serial.println();
    if (!BLEConnected) {
      BLEConnected = true;
      drawStatusBar();
    }
  }
};

class PN532ServerCallbacks : public BLEServerCallbacks {
public:
  void onConnect(BLEServer *pServer, NimBLEConnInfo &connInfo) override {
    BLEConnected = true;
    drawStatusBar();
  }

  void onDisconnect(NimBLEServer *pServer, NimBLEConnInfo &connInfo,
                    int reason) override {
    BLEConnected = false;
    drawStatusBar();
    // Restart advertising after disconnection
    pServer->getAdvertising()->start();
  }
};

bool PN532KillerTools::enableBleDataTransfer() {
  if (bleDataTransferEnabled)
    return true;

  BLEDevice::init("WILLY-PN532-BLE");
  pServer = BLEDevice::createServer();
  if (!pServer) {
    displayError("Falha servidor BLE");
    return false;
  }

  // Set server callbacks to handle connection/disconnection
  pServer->setCallbacks(new PN532ServerCallbacks());

  pService = pServer->createService("0000fff0-0000-1000-8000-00805f9b34fb");
  if (!pService) {
    displayError("Falha servico BLE");
    return false;
  }

  pTxCharacteristic = pService->createCharacteristic(
      "0000fff1-0000-1000-8000-00805f9b34fb",
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);

  if (!pTxCharacteristic) {
    displayError("Falha BLE TX");
    return false;
  }

  pRxCharacteristic = pService->createCharacteristic(
      "0000fff2-0000-1000-8000-00805f9b34fb",
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);

  if (!pRxCharacteristic) {
    displayError("Falha BLE RX");
    return false;
  }

  // Log and forward any writes from client to UART
  pRxCharacteristic->setCallbacks(new RxCharacteristicCallbacks());

  // Optional: also set callback on TX to detect client writing wrong
  // characteristic
  pTxCharacteristic->setCallbacks(new RxCharacteristicCallbacks());

  pService->start();

  // Configure advertising
  BLEAdvertising *pAdvertising = pServer->getAdvertising();
  pAdvertising->addServiceUUID(pService->getUUID());
  pAdvertising->start();

  bleDataTransferEnabled = true;
  displayInfo("BLE ligado");
  delay(100);
  return true;
}

bool PN532KillerTools::disableBleDataTransfer() {
  if (!bleDataTransferEnabled)
    return true;

  if (pServer) {
    pServer->getAdvertising()->stop();
#if defined(CONFIG_IDF_TARGET_ESP32C5)
    esp_bt_controller_deinit();
#else
    BLEDevice::deinit();
#endif
  }

  pServer = nullptr;
  pService = nullptr;
  pTxCharacteristic = nullptr;
  pRxCharacteristic = nullptr;

  bleDataTransferEnabled = false;
  BLEConnected = false;
  displayInfo("BLE desligado");
  delay(100);
  return true;
}

bool PN532KillerTools::enableUdpDataTransfer() {
  if (_udpEnabled)
    return true;
  // Ensure WiFi active
  if (!(WiFi.isConnected() || WiFi.getMode() == WIFI_AP ||
        WiFi.getMode() == WIFI_AP_STA)) {
    displayError("Sem WiFi");
    return false;
  }
  if (!_udp.begin(18888)) {
    displayError("Falha UDP");
    return false;
  }
  _udpEnabled = true;
  _udpHasRemote = false; // wait for first packet to learn remote
  _udpLastPacketMs = millis();

  // UI display
  displayBanner();
  printSubtitle("Leitor via UDP");

  IPAddress ip;
  if (WiFi.isConnected()) {
    ip = WiFi.localIP();
  } else if (WiFi.getMode() == WIFI_AP || WiFi.getMode() == WIFI_AP_STA) {
    ip = WiFi.softAPIP();
  } else {
    ip = IPAddress(0, 0, 0, 0);
  }
  String ipLine = String("UDP:") + ip.toString();
  String portLine = String("Porta: 18888");

  tft.setTextSize(FM);
  int margin = tftWidth / 16;
  if (margin < 6)
    margin = 6;
  if (margin > 24)
    margin = 24;
  int blockW = tftWidth - margin * 2;
  int baseY = tftHeight / 2 - 10;
  tft.fillRect(margin - 4, baseY - 4, blockW + 8, FM * 24 + 8, TFT_BLACK);
  tft.setCursor(margin, baseY);
  tft.print(ipLine);
  tft.setCursor(margin, baseY + FM * 12);
  tft.print(portLine);
  printCenterFootnote("Aguardando cliente UDP...");

  delay(150);
  return true;
}

bool PN532KillerTools::disableUdpDataTransfer() {
  if (!_udpEnabled)
    return true;
  _udp.stop();
  _udpEnabled = false;
  _udpHasRemote = false;
  displayInfo("UDP desligado");
  delay(100);
  return true;
}

bool PN532KillerTools::enableTcpDataTransfer() {
  if (_tcpEnabled)
    return true;
  if (!(WiFi.isConnected() || WiFi.getMode() == WIFI_AP ||
        WiFi.getMode() == WIFI_AP_STA)) {
    displayError("Sem WiFi");
    return false;
  }
  _tcpServer.begin();
  _tcpServer.setNoDelay(true);
  _tcpEnabled = true;
  _tcpHasClient = false;
  _tcpLastPacketMs = millis();

  displayBanner();
  printSubtitle("Leitor via TCP");
  IPAddress ip = WiFi.isConnected() ? WiFi.localIP() : WiFi.softAPIP();
  tft.setTextSize(FM);
  int margin = tftWidth / 16;
  if (margin < 6)
    margin = 6;
  if (margin > 24)
    margin = 24;
  int baseY = tftHeight / 2 - 10;
  tft.fillRect(margin - 4, baseY - 4, tftWidth - margin * 2 + 8, FM * 24 + 8,
               TFT_BLACK);
  tft.setCursor(margin, baseY);
  tft.print(String("TCP:") + ip.toString());
  tft.setCursor(margin, baseY + FM * 12);
  tft.print("Porta: 18889");
  printCenterFootnote("Aguardando cliente TCP...");
  delay(150);
  return true;
}

bool PN532KillerTools::disableTcpDataTransfer() {
  if (!_tcpEnabled)
    return true;
  if (_tcpClient)
    _tcpClient.stop();
  _tcpServer.stop();
  _tcpEnabled = false;
  _tcpHasClient = false;
  displayInfo("TCP desligado");
  delay(100);
  return true;
}

void PN532KillerTools::wifiSelectMenu(bool tcp) {
  displayBanner();
  printSubtitle(tcp ? "Rede TCP" : "Rede UDP");
  printCenterFootnote("Escolha a rede");
  bool connected = false;
  std::vector<Option> selOptions = {
      {"Minha rede", [&]() { connected = wifiConnectMenu(); }},
      {"Criar rede",
       [&]() {
         displayInfo("Criando rede...");
         WiFi.mode(WIFI_AP);
         connected = WiFi.softAP(tcp ? "WILLY-TCP" : "WILLY-UDP", "", 6);
         delay(200);
       }},
      {"Voltar", [&]() {}},
  };
  loopOptions(selOptions);
  if (!connected)
    return;
  if (tcp)
    enableTcpDataTransfer();
  else
    enableUdpDataTransfer();
}
#endif
