#include "willy_selfcheck.h"
#include <globals.h>
#include <Wire.h>
#include <SPI.h>
#include <LittleFS.h>
#include <HardwareSerial.h>
#include "esp32-hal-psram.h"

namespace {

enum St { PENDINGk, OKk, FAILk, SKIPk };
struct Item {
  const char *name;
  St st;
};

bool takeSpi() {
  if (spiMutex) return xSemaphoreTake(spiMutex, pdMS_TO_TICKS(200)) == pdTRUE;
  return true;
}
void giveSpi() {
  if (spiMutex) xSemaphoreGive(spiMutex);
}

bool i2cAt(uint8_t a) {
  Wire.beginTransmission(a);
  return Wire.endTransmission() == 0;
}

// CC1101: read VERSION register (0x31) in read+burst mode; a real chip answers
// with a non-trivial value (0x14/0x04/0x17). Bus floating returns 0x00/0xFF.
bool probeCC1101() {
  pinMode(CC1101_CS_PIN, OUTPUT);
  digitalWrite(CC1101_CS_PIN, HIGH);
  CC_NRF_SPI.begin(CC1101_SCK_PIN, CC1101_MISO_PIN, CC1101_MOSI_PIN);
  if (!takeSpi()) return false;
  CC_NRF_SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(CC1101_CS_PIN, LOW);
  CC_NRF_SPI.transfer(0x31 | 0xC0);
  uint8_t v = CC_NRF_SPI.transfer(0x00);
  digitalWrite(CC1101_CS_PIN, HIGH);
  CC_NRF_SPI.endTransaction();
  giveSpi();
  return (v != 0x00 && v != 0xFF);
}

// nRF24: read CONFIG register (0x00); a present radio drives MISO, so the value
// differs from an all-0x00/all-0xFF floating bus.
bool probeNRF(uint8_t cs, uint8_t ce) {
  pinMode(ce, OUTPUT);
  digitalWrite(ce, LOW);
  pinMode(cs, OUTPUT);
  digitalWrite(cs, HIGH);
  CC_NRF_SPI.begin(NRF24_SCK_PIN, NRF24_MISO_PIN, NRF24_MOSI_PIN);
  if (!takeSpi()) return false;
  CC_NRF_SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
  digitalWrite(cs, LOW);
  CC_NRF_SPI.transfer(0x00); // R_REGISTER | CONFIG
  uint8_t c = CC_NRF_SPI.transfer(0xFF);
  digitalWrite(cs, HIGH);
  CC_NRF_SPI.endTransaction();
  giveSpi();
  return (c != 0x00 && c != 0xFF);
}

// GPS: listen on the UART for a NMEA sentence start ('$') for a short window.
bool probeGPS() {
  HardwareSerial gps(1);
  gps.begin(GPS_BAUD, SERIAL_8N1, GPS_SERIAL_RX, GPS_SERIAL_TX);
  unsigned long t = millis();
  bool seen = false;
  while (millis() - t < 500) {
    if (gps.available() && gps.read() == '$') {
      seen = true;
      break;
    }
  }
  gps.end();
  return seen;
}

// ILI9341 answers 0x9341 to "Read ID4" (0xD3). Write-only wiring reads garbage,
// so a mismatch means "could not verify", not a defect.
bool tftAnswers() {
  return tft.readcommand8(0xD3, 2) == 0x93 && tft.readcommand8(0xD3, 3) == 0x41;
}

uint16_t colorFor(St s) {
  switch (s) {
  case OKk: return TFT_GREEN;
  case FAILk: return TFT_RED;
  case SKIPk: return TFT_YELLOW;
  default: return TFT_DARKGREY;
  }
}
const char *markFor(St s) {
  switch (s) {
  case OKk: return "[OK]";
  case FAILk: return "[--]";
  case SKIPk: return "[??]";
  default: return "[  ]";
  }
}

} // namespace

void willyRunSelfCheck() {
  const int N = 11;
  char sdName[16] = "Cartao SD";
  if (sdcardMounted)
    snprintf(sdName, sizeof(sdName), "SD %.1f GB", SD.cardSize() / 1e9);
  Item items[N] = {
      {"TFT ILI9341", PENDINGk},  {"Touch XPT2046", PENDINGk},
      {"PSRAM", PENDINGk},        {"LittleFS", PENDINGk},
      {sdName, PENDINGk},     {"PN532 (I2C)", PENDINGk},
      {"DS3231 RTC", PENDINGk},   {"CC1101 433", PENDINGk},
      {"nRF24 #1", PENDINGk},     {"nRF24 #2", PENDINGk},
      {"GPS NEO-6M", PENDINGk},
  };

  Wire.begin(GROVE_SDA, GROVE_SCL);

  const int W = tftWidth, H = tftHeight;
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setTextSize(2);
  tft.drawString("SELF-CHECK", 10, 8);
  tft.setTextSize(1);
  tft.drawString("[??] = nao verificado", 10, 28);

  auto draw = [&](int done) {
    const int y0 = 42, rh = 15, colW = W / 2;
    for (int i = 0; i < N; i++) {
      int cx = (i >= 6) ? colW : 10;
      int row = (i >= 6) ? (i - 6) : i;
      int y = y0 + row * rh;
      tft.fillRect(cx, y, colW - 12, rh, TFT_BLACK);
      tft.setTextColor(colorFor(items[i].st), TFT_BLACK);
      tft.drawString(String(markFor(items[i].st)) + " " + items[i].name, cx, y);
    }
    int bx = 10, by = H - 24, bw = W - 72, bh = 12;
    tft.drawRect(bx, by, bw, bh, TFT_CYAN);
    tft.fillRect(bx + 1, by + 1, (bw - 2) * done / N, bh - 2, TFT_CYAN);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    char pc[8];
    snprintf(pc, sizeof(pc), "%3d%%", done * 100 / N);
    tft.drawString(pc, bx + bw + 8, by + 2);
  };

  draw(0);
  for (int i = 0; i < N; i++) {
    St r = FAILk;
    switch (i) {
    case 0: r = tftAnswers() ? OKk : SKIPk; break;
    case 1: r = SKIPk; break; // XPT2046 has no ID: silent unless touched
    case 2: r = psramFound() ? OKk : FAILk; break;
    case 3: r = (LittleFS.totalBytes() > 0) ? OKk : FAILk; break;
    case 4: r = sdcardMounted ? OKk : FAILk; break;
    case 5: r = i2cAt(0x24) ? OKk : FAILk; break; // PN532
    case 6: r = i2cAt(0x68) ? OKk : FAILk; break; // DS3231
    case 7: r = probeCC1101() ? OKk : FAILk; break;
    case 8: r = probeNRF(NRF24_CS_PIN, NRF24_CE_PIN) ? OKk : FAILk; break;
    case 9: r = probeNRF(NRF24_CS2_PIN, NRF24_CE2_PIN) ? OKk : FAILk; break;
    case 10: r = probeGPS() ? OKk : FAILk; break;
    }
    items[i].st = r;
    draw(i + 1);
    Serial.printf("[SELFCHECK] %-16s %s\n", items[i].name,
                  r == OKk ? "OK" : (r == SKIPk ? "SKIP" : "FAIL"));
    delay(160);
  }
  delay(900);
}
