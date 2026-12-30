/*
  ===========================================
       Copyright (c) 2017 Stefan Kremser
              github.com/spacehuhn
  ===========================================
*/
#include "sniffer.h"
/* include all necessary libraries */
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
// #include "esp_wifi_internal.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "lwip/err.h"
// #include "esp_event_loop.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include <algorithm>
#include <ctype.h>
#include <map>
#include <set>
#include <vector>

#include "FS.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/wifi/wifi_common.h"
#include <Arduino.h>
#include <globals.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(ESP32)
#include "FS.h"
// #include "SD.h"
#else
#include <SPI.h>
#include <SdFat.h>
#endif
#include "modules/wifi/wifi_atks.h" // to use deauth frames and cmds

//===== SETTINGS =====//
#define FILENAME "raw_"
#define SAVE_INTERVAL 10     // save new file every 30s
#define CHANNEL_HOPPING true // if true it will scan on all channels
#define HOP_INTERVAL 214     // in ms (only necessary if channelHopping is true)
#define DEAUTH_INTERVAL (15 * 1000) // Send deauth packets every ms
#define EAPOL_ONLY true

//===== OPTIMIZED SETTINGS =====//
#define ADAPTIVE_HOPPING true // Enable adaptive channel hopping
#define MIN_HOP_INTERVAL 100  // Minimum hop interval (ms)
#define MAX_HOP_INTERVAL 1000 // Maximum hop interval (ms)
#define ACTIVITY_THRESHOLD 5  // Packets per second to consider channel active

//===== Run-Time variables =====//
unsigned long lastTime = 0;
unsigned long lastChannelChange = 0;
uint32_t lastRedraw = 0;
uint8_t ch = 0;
bool rawFileOpen = false;
bool isLittleFS = true;
bool littleFsWasFull = false; // true when we exit because LittleFS ran out
volatile bool littleFsSpaceAvailable = true;
int num_EAPOL = 0;
int num_HS = 0;
int num_PMKID = 0;
uint32_t packet_counter = 0;
uint32_t deauth_counter = 0;
uint32_t beacon_frames = 0;
uint32_t start_time = 0;
long deauth_tmp = 0;

//===== Adaptive Hopping Variables =====//
uint32_t channelActivity[14] = {0};     // Activity counter per channel (1-14)
uint32_t channelLastActivity[14] = {0}; // Last activity timestamp per channel
uint32_t currentHopInterval = HOP_INTERVAL; // Current adaptive hop interval
uint32_t lastHopTime = 0;

File _pcap_file;
File _deauth_file;
bool deauthFileOpen = false;
SnifferMode currentMode = SnifferMode::HandshakesOnly;
bool sdDetected = false;
FS *activeFs = &LittleFS;
SemaphoreHandle_t fileMutex = nullptr;
QueueHandle_t snifferQueue = nullptr;
TaskHandle_t snifferWriterHandle = nullptr;
StaticSemaphore_t fileMutexBuffer;
SemaphoreHandle_t handshakeMutex = nullptr;
StaticSemaphore_t handshakeMutexBuffer;
std::set<BeaconList> registeredBeacons;
std::set<String> SavedHS; // Saves the MAC of beacon HS detected in the session
String filename = "/WillyPCAP/" + (String)FILENAME + ".pcap";
String deauthFilename = "/WillyPCAP/deauth_0.pcap";
int deauthFileIndex = 0;
int rawFileIndex = 0;
std::map<uint64_t, String> beaconSsidCache;
const size_t MAX_CAPTURE_SSID_LEN = 32;
const size_t SNIFFER_QUEUE_DEPTH = 48;
std::set<uint64_t> handshakeReadyBssids;
portMUX_TYPE handshakeReadyMux = portMUX_INITIALIZER_UNLOCKED;
std::set<uint64_t> pmkidSavedBssids; // APs whose PMKID was already written this session
std::set<uint64_t> handshakeBeaconLogged;

// --- New globals for beacon last-seen tracking & cleanup ---
std::map<uint64_t, uint32_t>
    beaconLastSeen; // key = macToKey(mac) -> last seen millis()
const uint32_t BEACON_TIMEOUT_MS = 120000; // 2 minutes
unsigned long lastBeaconCleanup = 0;

struct SnifferQueueItem {
  wifi_promiscuous_pkt_t *packet = nullptr;
  uint32_t ts_sec = 0;
  uint32_t ts_usec = 0;
  uint16_t raw_len = 0;
  wifi_promiscuous_pkt_type_t type = WIFI_PKT_MISC;
  bool isBeacon = false;
  bool isHandshakeFrame = false;
  bool isDeauthFrame = false;
  bool saveRaw = false;
  bool saveHandshake = false;
  bool saveDeauth = false;
  uint8_t bssid[6] = {0};
  char ssid[MAX_CAPTURE_SSID_LEN + 1] = {0};
};

struct FrameInfo {
  bool valid = false;
  bool isBeacon = false;
  bool isDeauth = false;
  bool isEapol = false;
  int eapolMsgNum = -1;
  uint8_t apAddr[6] = {0};
  uint64_t apKey = 0;
  String ssid;
};

static bool ensureSnifferBackend();
static void snifferWriterTask(void *param);
static wifi_promiscuous_pkt_t *
duplicatePacket(const wifi_promiscuous_pkt_t *pkt, uint16_t length);
static void releasePacketCopy(wifi_promiscuous_pkt_t *packet);
static uint64_t macToKey(const void *mac); // changed to const void *
static void copyMac(uint8_t *dest, const uint8_t *src);
static String extractSsid(const wifi_promiscuous_pkt_t *packet);
static void copySsidToBuffer(const String &ssid, char *buffer, size_t len);
static String sanitizeSsid(const char *ssid);
static String macToHex(const uint8_t *mac);
static String buildHandshakePath(const uint8_t *mac, const char *ssid);
static bool handshakeFileExists(const String &path);
static bool shouldSaveBeaconForHandshake(const uint8_t *mac);
static void resetHandshakeTracking();
static bool handshakeRecordExists(const String &path);
static void registerHandshakeRecord(const String &path);
static bool handshakeBeaconRecorded(uint64_t key);
static void registerHandshakeBeacon(uint64_t key);
static void resetHandshakeBeaconCache();
static void ensureDirectories(FS &Fs);
static void openDeauthFile(FS &Fs);
static void closeRawFile();
static void closeDeauthFile();
static bool lockFileMutex(TickType_t ticks = portMAX_DELAY);
static void unlockFileMutex();
static String currentModeString();
static bool rawCaptureEnabled();
static bool handshakeCaptureEnabled();
static bool deauthCaptureEnabled();
static FrameInfo analyzeFrame(wifi_promiscuous_pkt_t *pkt);
static String resolveSsidForFrame(FrameInfo &info,
                                  const wifi_promiscuous_pkt_t *packet);
static void registerBeacon(const uint8_t *apAddr);

// --- PMKID / hashcat 22000 export ---
// Extracts the RSN PMKID KDE (OUI 00-0F-AC, type 04) from a captured EAPOL-Key
// M1 frame. Returns true and fills pmkid/ap/sta when a non-zero PMKID is found.
static bool extractPmkidFromEapol(const uint8_t *payload, int len,
                                  uint8_t pmkid_out[16], uint8_t ap_out[6],
                                  uint8_t sta_out[6]);
// Writes one hashcat 22000 line (WPA*01*...) for a captured PMKID, de-duped per
// AP for the session. Runs only in the writer task (safe for SD I/O).
static void savePmkidHc22000(const wifi_promiscuous_pkt_t *packet,
                             const char *ssidLabel);

// --- New helper prototypes ---
static void cleanupStaleBeacons();
static size_t countActiveBeaconsOnChannel(uint8_t channel);
static std::vector<String> recentSsidsOnChannel(uint8_t channel,
                                                size_t maxItems = 5);

// --Deauth sent clean
bool deauth_displayed = false;
unsigned long deauth_display_ts = 0;
const unsigned long DEAUTH_MSG_MS =
    1500; // how long to keep message visible (ms)

// message position/size (tweak width/height if needed)
const int DEAUTH_MSG_X = 10;
const int DEAUTH_MSG_Y = tftHeight - 27;
const int DEAUTH_MSG_W = 75;
const int DEAUTH_MSG_H = 8;
const uint16_t DEAUTH_BG = TFT_BLACK; // background color used to clear the text

//===== FUNCTIONS =====//

// Thank you 7h30th3r0n3 for helping me solve this issue! and for sharing your
// EAPOL/Handshake sniffer please, give stars to his project:
// https://github.com/7h30th3r0n3/Evil-M5Core2/

// Handshake detection
bool isItEAPOL(const wifi_promiscuous_pkt_t *packet) {
  const uint8_t *payload = packet->payload;
  int len = packet->rx_ctrl.sig_len;

  // length check to ensure packet is large enough for EAPOL (minimum length)
  if ((int)len <
      (24 + 8 +
       4)) { // 24 bytes for the MAC header, 8 for LLC/SNAP, 4 for EAPOL minimum
    return false;
  }

  // check for LLC/SNAP header indicating EAPOL payload
  // LLC: AA-AA-03, SNAP: 00-00-00-88-8E for EAPOL
  if (payload[24] == 0xAA && payload[25] == 0xAA && payload[26] == 0x03 &&
      payload[27] == 0x00 && payload[28] == 0x00 && payload[29] == 0x00 &&
      payload[30] == 0x88 && payload[31] == 0x8E) {
    return true;
  }

  // handle QoS tagging which shifts the start of the LLC/SNAP headers by 2
  // bytes check if the frame control field's subtype indicates a QoS data
  // subtype (0x08)
  if ((payload[0] & 0x0F) == 0x08) {
    // Adjust for the QoS Control field and recheck for LLC/SNAP header
    if (payload[26] == 0xAA && payload[27] == 0xAA && payload[28] == 0x03 &&
        payload[29] == 0x00 && payload[30] == 0x00 && payload[31] == 0x00 &&
        payload[32] == 0x88 && payload[33] == 0x8E) {
      return true;
    }
  }

  return false;
}

HandshakeTracker hsTracker;

bool handshakeUsable(
    const HandshakeTracker &hs) { // EAPOL Messages needed: 1+2 or 3+4
  return (hs.msg1 && hs.msg2) || (hs.msg3 && hs.msg4);
}

// Analyze the EAPOL Message Number
int classifyEapolMessage(const wifi_promiscuous_pkt_t *pkt) {
  const uint8_t *payload = pkt->payload;
  // QoS frames add 2 bytes to MAC header
  int qosOffset = ((payload[0] & 0x0F) == 0x08) ? 2 : 0;

  // Offset to Key Information field:
  // MAC header (24 + qosOffset) + LLC/SNAP (8) + EAPOL header (4) + Descriptor
  // Type (1)
  int keyInfoOffset = 24 + qosOffset + 8 + 4 + 1;

  if ((int)pkt->rx_ctrl.sig_len < keyInfoOffset + 2)
    return -1; // safety check

  uint16_t keyInfo = (payload[keyInfoOffset] << 8) | payload[keyInfoOffset + 1];

  bool install = keyInfo & (1 << 6);
  bool ack = keyInfo & (1 << 7);
  bool mic = keyInfo & (1 << 8);
  bool secure = keyInfo & (1 << 9);

  if (ack && !mic && !install)
    return 1; // Message 1
  if (!ack && mic && !install && !secure)
    return 2; // Message 2
  if (ack && mic && install)
    return 3; // Message 3
  if (!ack && mic && !install && secure)
    return 4; // Message 4

  return -1; // Unknown
}

bool matchesTargetAP(const wifi_promiscuous_pkt_t *pkt,
                     const uint8_t targetBssid[6]) {
  const uint8_t *payload = pkt->payload;

  const uint8_t *addr1 = payload + 4;
  const uint8_t *addr2 = payload + 10;
  const uint8_t *addr3 = payload + 16; // BSSID

  return memcmp(addr1, targetBssid, 6) == 0 ||
         memcmp(addr2, targetBssid, 6) == 0 ||
         memcmp(addr3, targetBssid, 6) == 0;
}

// Définition de l'en-tête d'un paquet PCAP
typedef struct pcaprec_hdr_s {
  uint32_t ts_sec;   /* timestamp secondes */
  uint32_t ts_usec;  /* timestamp microsecondes */
  uint32_t incl_len; /* nombre d'octets du paquet enregistrés dans le fichier */
  uint32_t orig_len; /* longueur réelle du paquet */
} pcaprec_hdr_t;

void saveHandshake(const wifi_promiscuous_pkt_t *packet, bool beacon, FS &Fs,
                   const char *ssidLabel) {
  // Construire le nom du fichier en utilisant les adresses MAC de l'AP et du
  // client
  const uint8_t *addr1 =
      packet->payload + 4; // Adresse du destinataire (Adresse 1)
  const uint8_t *addr2 =
      packet->payload + 10; // Adresse de l'expéditeur (Adresse 2)
  const uint8_t *bssid = packet->payload + 16; // Adresse BSSID (Adresse 3)
  const uint8_t *apAddr;

  if (memcmp(addr1, bssid, 6) == 0) {
    apAddr = addr1;
  } else {
    apAddr = addr2;
  }

  String sanitizedSsid = sanitizeSsid(ssidLabel);
  String filePath = buildHandshakePath(apAddr, sanitizedSsid.c_str());

  // Vérifier si le fichier existe déjà
  bool fichierExiste = handshakeFileExists(filePath);

  // Si probe est true et que le fichier n'existe pas, ignorer l'enregistrement
  if (beacon && !fichierExiste) {
    return;
  }

  // Ouvrir le fichier en mode ajout si existant sinon en mode écriture
  File fichierPcap =
      Fs.open(filePath, FILE_APPEND); // if the file already exists in the new
                                      // session, will overwrite it
  if (!fichierPcap) {
    Serial.println("Fail creating the EAPOL/Handshake PCAP file");
    return;
  }

  if (!beacon && !fichierExiste) {
    // Serial.println("New EAPOL/Handshake PCAP file, writing header");
    registerHandshakeRecord(filePath);
    num_HS++;
    writeHeader(fichierPcap);
    markHandshakeReady(macToKey(apAddr));
  }
  if (beacon && fichierExiste) {
    uint64_t beaconKey = macToKey(apAddr);
    if (handshakeBeaconRecorded(beaconKey)) {
      fichierPcap.close();
      return;
    }
    registerHandshakeBeacon(beaconKey);
  }

  // Écrire l'en-tête du paquet et le paquet lui-même dans le fichier
  pcaprec_hdr_t pcap_packet_header;
  pcap_packet_header.ts_sec = packet->rx_ctrl.timestamp / 1000000;
  pcap_packet_header.ts_usec = packet->rx_ctrl.timestamp % 1000000;
  pcap_packet_header.incl_len = packet->rx_ctrl.sig_len;
  pcap_packet_header.orig_len = packet->rx_ctrl.sig_len;
  fichierPcap.write((const byte *)&pcap_packet_header, sizeof(pcaprec_hdr_t));
  fichierPcap.write(packet->payload, packet->rx_ctrl.sig_len);
  fichierPcap.close();
}

//===== PMKID extraction + hashcat 22000 export =====//

// Offsets inside the EAPOL-Key body (from the descriptor type byte) up to the
// start of the Key Data Length field. WPA2 key MIC is 16 bytes.
// desc(1)+keyinfo(2)+keylen(2)+replay(8)+nonce(32)+iv(16)+rsc(8)+id(8)+mic(16)
static const int EAPOL_KEY_DATA_LEN_OFFSET = 93;

static bool extractPmkidFromEapol(const uint8_t *payload, int len,
                                  uint8_t pmkid_out[16], uint8_t ap_out[6],
                                  uint8_t sta_out[6]) {
  if (!payload || len < 36)
    return false;

  // QoS data frames push the LLC/SNAP header forward by 2 bytes.
  const int macHdr = ((payload[0] & 0x0F) == 0x08) ? 26 : 24;

  // Confirm LLC/SNAP + EAPOL ethertype (0x888E) right after the MAC header.
  if (len < macHdr + 8)
    return false;
  const uint8_t *snap = payload + macHdr;
  if (!(snap[0] == 0xAA && snap[1] == 0xAA && snap[2] == 0x03 &&
        snap[6] == 0x88 && snap[7] == 0x8E))
    return false;

  // EAPOL header (4) then EAPOL-Key body.
  const int eapolBody = macHdr + 8 + 4;
  const int keyDataLenOff = eapolBody + EAPOL_KEY_DATA_LEN_OFFSET;
  if (len < keyDataLenOff + 2)
    return false;

  // Only M1 (AP->STA) carries the PMKID: Key Info has ACK set, MIC clear.
  const uint16_t keyInfo = (payload[eapolBody + 1] << 8) | payload[eapolBody + 2];
  const bool ack = keyInfo & (1 << 7);
  const bool mic = keyInfo & (1 << 8);
  if (!ack || mic)
    return false;

  const int keyDataLen = (payload[keyDataLenOff] << 8) | payload[keyDataLenOff + 1];
  const int keyDataOff = keyDataLenOff + 2;
  if (keyDataLen < 20 || len < keyDataOff + keyDataLen)
    return false;

  // Scan the Key Data for the RSN PMKID KDE: ... 00 0F AC 04 <16 PMKID>.
  for (int i = keyDataOff; i + 4 + 16 <= keyDataOff + keyDataLen; i++) {
    if (payload[i] == 0x00 && payload[i + 1] == 0x0F && payload[i + 2] == 0xAC &&
        payload[i + 3] == 0x04) {
      const uint8_t *pmkid = payload + i + 4;
      bool allZero = true;
      for (int b = 0; b < 16; b++)
        if (pmkid[b] != 0) {
          allZero = false;
          break;
        }
      if (allZero)
        return false; // zero PMKID is not usable
      memcpy(pmkid_out, pmkid, 16);
      memcpy(sta_out, payload + 4, 6);  // addr1 = destination = STA
      memcpy(ap_out, payload + 10, 6);  // addr2 = source = AP (BSSID)
      return true;
    }
  }
  return false;
}

static void appendHex(String &dst, const uint8_t *data, size_t n) {
  static const char hx[] = "0123456789abcdef";
  for (size_t i = 0; i < n; i++) {
    dst += hx[data[i] >> 4];
    dst += hx[data[i] & 0x0F];
  }
}

static void savePmkidHc22000(const wifi_promiscuous_pkt_t *packet,
                             const char *ssidLabel) {
  uint8_t pmkid[16], ap[6], sta[6];
  if (!extractPmkidFromEapol(packet->payload, packet->rx_ctrl.sig_len, pmkid, ap,
                             sta))
    return;

  uint64_t apKey = macToKey(ap);
  if (pmkidSavedBssids.find(apKey) != pmkidSavedBssids.end())
    return; // already have this AP's PMKID this session

  // hashcat 22000 PMKID line: WPA*01*<pmkid>*<ap>*<sta>*<essid_hex>***
  String line = "WPA*01*";
  appendHex(line, pmkid, 16);
  line += "*";
  appendHex(line, ap, 6);
  line += "*";
  appendHex(line, sta, 6);
  line += "*";
  if (ssidLabel && ssidLabel[0] && strcmp(ssidLabel, "UNKNOWN") != 0)
    appendHex(line, (const uint8_t *)ssidLabel, strlen(ssidLabel));
  line += "***\n";

  if (lockFileMutex(pdMS_TO_TICKS(200))) {
    File f = activeFs->open("/WillyPCAP/pmkid/pmkid.hc22000", FILE_APPEND);
    if (f) {
      f.print(line);
      f.close();
      pmkidSavedBssids.insert(apKey);
      num_PMKID++;
    }
    unlockFileMutex();
  }
}

#ifdef WILLY_PMKID_SELFTEST
// Minimal self-check: a synthetic non-QoS EAPOL M1 with a PMKID KDE must parse.
static void pmkidSelfTest() {
  uint8_t f[200];
  memset(f, 0, sizeof(f));
  f[0] = 0x88; // keep non-QoS path: (f[0] & 0x0F)=0x08 would be QoS -> use 0x08? no
  f[0] = 0x08; // data frame, non-QoS subtype -> macHdr 24
  for (int i = 0; i < 6; i++) {
    f[4 + i] = 0xAA;  // STA
    f[10 + i] = 0xBB; // AP
  }
  uint8_t snap[8] = {0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00, 0x88, 0x8E};
  memcpy(f + 24, snap, 8);
  const int body = 24 + 8 + 4;
  f[body + 1] = 0x00;
  f[body + 2] = 0x80; // key info: ACK set (bit7), MIC clear
  const int kdl = body + EAPOL_KEY_DATA_LEN_OFFSET;
  f[kdl] = 0x00;
  f[kdl + 1] = 0x16; // key data len = 22 (DD 14 00 0F AC 04 + 16)
  int kd = kdl + 2;
  f[kd] = 0xDD;
  f[kd + 1] = 0x14;
  f[kd + 2] = 0x00;
  f[kd + 3] = 0x0F;
  f[kd + 4] = 0xAC;
  f[kd + 5] = 0x04;
  for (int i = 0; i < 16; i++)
    f[kd + 6 + i] = 0x10 + i;
  uint8_t pm[16], ap[6], sta[6];
  bool ok = extractPmkidFromEapol(f, kd + 6 + 16, pm, ap, sta);
  Serial.printf("[PMKID selftest] parse=%d ap0=%02X sta0=%02X pm0=%02X\n", ok,
                ap[0], sta[0], pm[0]);
}
#endif

static String sanitizeSsid(const char *ssid) {
  if (!ssid || ssid[0] == '\0') {
    return "UNKNOWN";
  }
  String sanitized = "";
  for (size_t i = 0; ssid[i] != '\0' && i < MAX_CAPTURE_SSID_LEN; ++i) {
    const char c = ssid[i];
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
      sanitized += c;
    } else {
      sanitized += '_';
    }
  }
  if (sanitized.length() == 0) {
    sanitized = "UNKNOWN";
  }
  return sanitized;
}

static String macToHex(const uint8_t *mac) {
  char buffer[13] = {0};
  sprintf(buffer, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3],
          mac[4], mac[5]);
  return String(buffer);
}

static bool handshakeFileExists(const String &path) {
  return handshakeRecordExists(path);
}

static String buildHandshakePath(const uint8_t *mac, const char *ssid) {
  String path = "/WillyPCAP/handshakes/HS_" + macToHex(mac);
  if (ssid && ssid[0] != '\0') {
    path += "_";
    path += ssid;
  }
  path += ".pcap";
  return path;
}

static bool shouldSaveBeaconForHandshake(const uint8_t *mac) {
  if (!mac)
    return false;
  uint64_t key = macToKey(mac);
  bool ready = false;
  portENTER_CRITICAL(&handshakeReadyMux);
  ready = handshakeReadyBssids.find(key) != handshakeReadyBssids.end();
  portEXIT_CRITICAL(&handshakeReadyMux);
  return ready;
}

void markHandshakeReady(uint64_t key) {
  portENTER_CRITICAL(&handshakeReadyMux);
  handshakeReadyBssids.insert(key);
  portEXIT_CRITICAL(&handshakeReadyMux);
}

static void resetHandshakeTracking() {
  portENTER_CRITICAL(&handshakeReadyMux);
  handshakeReadyBssids.clear();
  portEXIT_CRITICAL(&handshakeReadyMux);
}

static bool handshakeRecordExists(const String &path) {
  if (!handshakeMutex) {
    return SavedHS.find(path) != SavedHS.end();
  }
  if (xSemaphoreTake(handshakeMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    bool exists = SavedHS.find(path) != SavedHS.end();
    xSemaphoreGive(handshakeMutex);
    return exists;
  }
  return SavedHS.find(path) != SavedHS.end();
}

static void registerHandshakeRecord(const String &path) {
  if (!handshakeMutex) {
    SavedHS.insert(path);
    return;
  }
  if (xSemaphoreTake(handshakeMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    SavedHS.insert(path);
    if (SavedHS.size() > 100) {
      SavedHS.erase(SavedHS.begin());
    }
    xSemaphoreGive(handshakeMutex);
  } else {
    SavedHS.insert(path);
    if (SavedHS.size() > 100) {
      SavedHS.erase(SavedHS.begin());
    }
  }
}

static bool handshakeBeaconRecorded(uint64_t key) {
  if (!handshakeMutex) {
    return handshakeBeaconLogged.find(key) != handshakeBeaconLogged.end();
  }
  if (xSemaphoreTake(handshakeMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    bool exists =
        handshakeBeaconLogged.find(key) != handshakeBeaconLogged.end();
    xSemaphoreGive(handshakeMutex);
    return exists;
  }
  return handshakeBeaconLogged.find(key) != handshakeBeaconLogged.end();
}

static void registerHandshakeBeacon(uint64_t key) {
  if (!handshakeMutex) {
    handshakeBeaconLogged.insert(key);
    return;
  }
  if (xSemaphoreTake(handshakeMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    handshakeBeaconLogged.insert(key);
    xSemaphoreGive(handshakeMutex);
  } else {
    handshakeBeaconLogged.insert(key);
  }
}

static void resetHandshakeBeaconCache() {
  if (!handshakeMutex) {
    handshakeBeaconLogged.clear();
    return;
  }
  if (xSemaphoreTake(handshakeMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    handshakeBeaconLogged.clear();
    xSemaphoreGive(handshakeMutex);
  } else {
    handshakeBeaconLogged.clear();
  }
}

static void registerBeacon(const uint8_t *apAddr) {
  if (!apAddr)
    return;
  BeaconList beacon;
  memcpy(beacon.MAC, apAddr, sizeof(beacon.MAC));
  beacon.channel = ch;
  registeredBeacons.insert(beacon);
  if (registeredBeacons.size() > 500) {
    registeredBeacons.erase(registeredBeacons.begin());
  }
}

static String resolveSsidForFrame(FrameInfo &info,
                                  const wifi_promiscuous_pkt_t *packet) {
  if (!packet)
    return "";
  if (info.isBeacon) {
    beacon_frames++;
    String ssid = extractSsid(packet);
    beaconSsidCache[info.apKey] = ssid;
    return ssid;
  }
  auto it = beaconSsidCache.find(info.apKey);
  if (it != beaconSsidCache.end()) {
    return it->second;
  }
  return "";
}

static FrameInfo analyzeFrame(wifi_promiscuous_pkt_t *pkt) {
  FrameInfo info;
  (void)pkt;
  const uint16_t len = pkt->rx_ctrl.sig_len;
  if (len < 24) {
    return info;
  }

  info.valid = true;
  const uint8_t *frame = pkt->payload;
  const uint16_t frameControl = (uint16_t)frame[0] | ((uint16_t)frame[1] << 8);
  const uint8_t frameType = (frameControl & 0x0C) >> 2;
  const uint8_t frameSubType = (frameControl & 0xF0) >> 4;

  const uint8_t *addr1 = frame + 4;
  const uint8_t *addr2 = frame + 10;
  const uint8_t *bssid = frame + 16;
  const uint8_t *apAddr = (memcmp(addr1, bssid, 6) == 0) ? addr1 : addr2;
  copyMac(info.apAddr, apAddr);
  info.apKey = macToKey(info.apAddr);

  info.isBeacon = (frameType == 0x00 && frameSubType == 0x08);
  info.isDeauth =
      (frameType == 0x00) && (frameSubType == 0x0C || frameSubType == 0x0A);
  info.isEapol = isItEAPOL(pkt);

  if (info.isEapol && matchesTargetAP(pkt, targetBssid)) {
    int msg = classifyEapolMessage(pkt);
    info.eapolMsgNum = msg;
    // Update handshake tracker
    switch (msg) {
    case 1:
      hsTracker.msg1 = true;
      break;
    case 2:
      hsTracker.msg2 = true;
      break;
    case 3:
      hsTracker.msg3 = true;
      break;
    case 4:
      hsTracker.msg4 = true;
      break;
    }
  }

  info.ssid = resolveSsidForFrame(info, pkt);
  if (info.isBeacon) {
    registerBeacon(info.apAddr);
    // UPDATE last-seen timestamp for this beacon
    beaconLastSeen[info.apKey] = (uint32_t)millis();
  }

  return info;
}

static uint64_t macToKey(const void *mac) {
  const uint8_t *u = reinterpret_cast<const uint8_t *>(mac);
  uint64_t key = 0;
  for (int i = 0; i < 6; ++i) {
    key = (key << 8) | (uint64_t)u[i];
  }
  return key;
}

static void copyMac(uint8_t *dest, const uint8_t *src) { memcpy(dest, src, 6); }

static void copySsidToBuffer(const String &ssid, char *buffer, size_t len) {
  if (!buffer || len == 0)
    return;
  size_t copyLen = std::min<size_t>(ssid.length(), len - 1);
  memcpy(buffer, ssid.c_str(), copyLen);
  buffer[copyLen] = '\0';
}

static String extractSsid(const wifi_promiscuous_pkt_t *packet) {
  if (!packet)
    return "";
  const uint8_t *payload = packet->payload;
  int len = packet->rx_ctrl.sig_len;
  if (len < 36)
    return "";
  int offset = 36;
  while (offset + 1 < len) {
    uint8_t tagNumber = payload[offset];
    uint8_t tagLength = payload[offset + 1];
    if (offset + 2 + tagLength > len)
      break;
    if (tagNumber == 0x00) {
      String ssid = "";
      for (int i = 0; i < tagLength; ++i) {
        uint8_t chValue = payload[offset + 2 + i];
        if (isprint(chValue)) {
          ssid += (char)chValue;
        }
      }
      return ssid;
    }
    offset += 2 + tagLength;
  }
  return "";
}

static wifi_promiscuous_pkt_t *
duplicatePacket(const wifi_promiscuous_pkt_t *pkt, uint16_t length) {
  size_t total = sizeof(wifi_pkt_rx_ctrl_t) + length;
  uint8_t *buffer =
      (uint8_t *)heap_caps_malloc(total, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  if (!buffer) {
    buffer = (uint8_t *)heap_caps_malloc(total, MALLOC_CAP_8BIT);
  }
  if (!buffer) {
    buffer = (uint8_t *)malloc(total);
  }
  if (!buffer) {
    ESP_LOGE("sniffer", "Failed to allocate buffer of size %zu", total);
    assert(false && "Buffer allocation failed");
    return nullptr;
  }
  ESP_LOGD("sniffer", "Allocated buffer of size %zu at %p", total, buffer);
  auto *copy = reinterpret_cast<wifi_promiscuous_pkt_t *>(buffer);
  memcpy(copy, pkt, sizeof(wifi_pkt_rx_ctrl_t));
  memcpy(buffer + sizeof(wifi_pkt_rx_ctrl_t), pkt->payload, length);
  copy->rx_ctrl.sig_len = length;
  return copy;
}

static void releasePacketCopy(wifi_promiscuous_pkt_t *packet) {
  if (!packet)
    return;
  ESP_LOGD("sniffer", "Freeing buffer at %p", packet);
  heap_caps_free(packet);
}

static bool lockFileMutex(TickType_t ticks) {
  if (!fileMutex)
    return true;
  return xSemaphoreTake(fileMutex, ticks) == pdTRUE;
}

static void unlockFileMutex() {
  if (!fileMutex)
    return;
  xSemaphoreGive(fileMutex);
}

static void ensureDirectories(FS &Fs) {
  if (!Fs.exists("/WillyPCAP")) {
    Fs.mkdir("/WillyPCAP");
  }
  if (!Fs.exists("/WillyPCAP/handshakes")) {
    Fs.mkdir("/WillyPCAP/handshakes");
  }
  if (!Fs.exists("/WillyPCAP/pmkid")) {
    Fs.mkdir("/WillyPCAP/pmkid");
  }
}

static void openDeauthFile(FS &Fs) {
  ensureDirectories(Fs);
  closeDeauthFile();
  deauthFilename = "/WillyPCAP/deauth_" + String(deauthFileIndex) + ".pcap";
  while (Fs.exists(deauthFilename)) {
    deauthFileIndex++;
    deauthFilename = "/WillyPCAP/deauth_" + String(deauthFileIndex) + ".pcap";
  }
  if (lockFileMutex(pdMS_TO_TICKS(200))) {
    _deauth_file = Fs.open(deauthFilename, FILE_WRITE);
    deauthFileOpen = _deauth_file && writeHeader(_deauth_file);
    unlockFileMutex();
    if (!deauthFileOpen) {
      Serial.println("Fail opening deauth capture file");
    }
  }
}

static void closeRawFile() {
  if (lockFileMutex(pdMS_TO_TICKS(200))) {
    if (_pcap_file) {
      _pcap_file.flush();
      _pcap_file.close();
    }
    rawFileOpen = false;
    unlockFileMutex();
  }
}

static void closeDeauthFile() {
  if (lockFileMutex(pdMS_TO_TICKS(200))) {
    if (_deauth_file) {
      _deauth_file.flush();
      _deauth_file.close();
    }
    deauthFileOpen = false;
    unlockFileMutex();
  }
}

static bool rawCaptureEnabled() {
  return currentMode == SnifferMode::Full && rawFileOpen && _pcap_file;
}
static bool handshakeCaptureEnabled() {
  return currentMode != SnifferMode::DeauthOnly;
}
static bool deauthCaptureEnabled() {
  return currentMode == SnifferMode::DeauthOnly && deauthFileOpen &&
         _deauth_file;
}

static String currentModeString() {
  switch (currentMode) {
  case SnifferMode::Full:
    return "Sniffer Completo";
  case SnifferMode::DeauthOnly:
    return "Quadros Deauth";
  default:
    return "EAPOL/Handshakes";
  }
}

static bool ensureSnifferBackend() {
  if (!fileMutex) {
    fileMutex = xSemaphoreCreateMutexStatic(&fileMutexBuffer);
  }
  if (!handshakeMutex) {
    handshakeMutex = xSemaphoreCreateMutexStatic(&handshakeMutexBuffer);
  }
  if (!snifferQueue) {
    snifferQueue = xQueueCreate(SNIFFER_QUEUE_DEPTH, sizeof(SnifferQueueItem));
  }
  if (!snifferQueue) {
    return false;
  }
  if (!snifferWriterHandle) {
#if SOC_CPU_CORES_NUM > 1
    BaseType_t res =
        xTaskCreatePinnedToCore(snifferWriterTask, "sniff_writer", 4096,
                                nullptr, 4, &snifferWriterHandle, 1);
#else
    BaseType_t res = xTaskCreate(snifferWriterTask, "sniff_writer", 4096,
                                 nullptr, 4, &snifferWriterHandle);
#endif
    if (res != pdPASS) {
      snifferWriterHandle = nullptr;
    }
  }
  return snifferWriterHandle != nullptr;
}

static void handleRawWrite(const SnifferQueueItem &item) {
  if (!rawCaptureEnabled() || !item.packet) {
    return;
  }
  if (lockFileMutex(pdMS_TO_TICKS(200))) {
    newPacketSD(item.ts_sec, item.ts_usec, item.raw_len, item.packet->payload,
                _pcap_file);
    unlockFileMutex();
  }
}

static void handleHandshakeWrite(const SnifferQueueItem &item) {
  if (!handshakeCaptureEnabled() || !item.packet) {
    return;
  }
  saveHandshake(item.packet, item.isBeacon, *activeFs, item.ssid);
  // EAPOL M1 frames may carry an RSN PMKID: export it clientless to hashcat
  // 22000 alongside the pcap. No-op for beacons and non-M1 frames.
  if (!item.isBeacon && item.isHandshakeFrame)
    savePmkidHc22000(item.packet, item.ssid);
}

static void handleDeauthWrite(const SnifferQueueItem &item) {
  if (!deauthCaptureEnabled() || !item.packet) {
    return;
  }
  if (lockFileMutex(pdMS_TO_TICKS(200))) {
    newPacketSD(item.ts_sec, item.ts_usec, item.raw_len, item.packet->payload,
                _deauth_file);
    unlockFileMutex();
  }
}

static void snifferWriterTask(void *param) {
  (void)param;
  SnifferQueueItem item;
  while (true) {
    if (xQueueReceive(snifferQueue, &item, portMAX_DELAY) == pdTRUE) {
      if (item.saveRaw) {
        handleRawWrite(item);
      }
      if (item.saveHandshake) {
        handleHandshakeWrite(item);
      }
      if (item.saveDeauth) {
        handleDeauthWrite(item);
      }
      releasePacketCopy(item.packet);
    }
  }
}

bool sniffer_prepare_storage(FS *fs, bool sdDetectedParam) {
  if (!ensureSnifferBackend()) {
    return false;
  }
  if (!fs) {
    fs = &LittleFS;
  }
  activeFs = fs;
  isLittleFS = (fs == &LittleFS);
  sdDetected = sdDetectedParam;
  ensureDirectories(*activeFs);
  littleFsSpaceAvailable = !isLittleFS || checkLittleFsSizeNM();
  littleFsWasFull = !littleFsSpaceAvailable && isLittleFS;
  if (currentMode == SnifferMode::Full && !sdDetected) {
    currentMode = SnifferMode::HandshakesOnly;
  }
  return true;
}

void sniffer_set_mode(SnifferMode mode) {
  if (mode == SnifferMode::Full && !sdDetected) {
    mode = SnifferMode::HandshakesOnly;
  }
  if (mode == currentMode) {
    return;
  }
  sniffer_wait_for_flush(500);
  if (currentMode == SnifferMode::Full) {
    closeRawFile();
  }
  if (currentMode == SnifferMode::DeauthOnly) {
    closeDeauthFile();
  }
  currentMode = mode;
  if (currentMode == SnifferMode::Full) {
    openFile(*activeFs);
  } else if (currentMode == SnifferMode::DeauthOnly) {
    openDeauthFile(*activeFs);
  } else {
    closeRawFile();
    closeDeauthFile();
  }
}

SnifferMode sniffer_get_mode() { return currentMode; }

bool sniffer_full_mode_available() { return sdDetected; }

void sniffer_wait_for_flush(uint32_t timeoutMs) {
  if (!snifferQueue) {
    return;
  }
  TickType_t start = xTaskGetTickCount();
  TickType_t deadline = pdMS_TO_TICKS(timeoutMs);
  while (uxQueueMessagesWaiting(snifferQueue) > 0) {
    vTaskDelay(pdMS_TO_TICKS(10));
    if (timeoutMs == 0) {
      continue;
    }
    if ((xTaskGetTickCount() - start) > deadline) {
      break;
    }
  }
}

void sniffer_reset_handshake_cache() {
  if (handshakeMutex &&
      xSemaphoreTake(handshakeMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    SavedHS.clear();
    xSemaphoreGive(handshakeMutex);
  } else {
    SavedHS.clear();
  }
  resetHandshakeTracking();
  resetHandshakeBeaconCache();
}

void printAddress(const uint8_t *addr) {
  for (int i = 0; i < 6; i++) {
    Serial.printf("%02X", addr[i]);
    if (i < 5)
      Serial.print(":");
  }
  Serial.println();
}

/* write packet to file */
void newPacketSD(uint32_t ts_sec, uint32_t ts_usec, uint32_t len, uint8_t *buf,
                 File pcap_file) {
  if (pcap_file) {

    uint32_t orig_len = len;
    uint32_t incl_len = len;
    // if(incl_len > snaplen) incl_len = snaplen; /* safty check that the packet
    // isn't too big (I ran into problems here) */

    pcap_file.write((uint8_t *)&ts_sec, sizeof(ts_sec));
    pcap_file.write((uint8_t *)&ts_usec, sizeof(ts_usec));
    pcap_file.write((uint8_t *)&incl_len, sizeof(incl_len));
    pcap_file.write((uint8_t *)&orig_len, sizeof(orig_len));

    pcap_file.write(buf, incl_len);
  }
}

bool writeHeader(File file) {
  uint32_t magic_number = 0xa1b2c3d4;
  uint16_t version_major = 2;
  uint16_t version_minor = 4;
  uint32_t thiszone = 0;
  uint32_t sigfigs = 0;
  uint32_t snaplen = 2500;
  uint32_t network = 105;

  if (file) {

    file.write((uint8_t *)&magic_number, sizeof(magic_number));
    file.write((uint8_t *)&version_major, sizeof(version_major));
    file.write((uint8_t *)&version_minor, sizeof(version_minor));
    file.write((uint8_t *)&thiszone, sizeof(thiszone));
    file.write((uint8_t *)&sigfigs, sizeof(sigfigs));
    file.write((uint8_t *)&snaplen, sizeof(snaplen));
    file.write((uint8_t *)&network, sizeof(network));

    return true;
  }
  return false;
}

/* will be executed on every packet the ESP32 gets while being in promiscuous
 * mode */
// Sniffer callback
void sniffer(void *buf, wifi_promiscuous_pkt_type_t type) {
  if (!snifferQueue && !ensureSnifferBackend()) {
    return;
  }
  // If using LittleFS to save .pcaps and storage is exhausted, stop promiscuous
  // mode
  if (isLittleFS && !littleFsSpaceAvailable) {
    littleFsWasFull = true; // storage triggered exit
    returnToMenu = true;
    esp_wifi_set_promiscuous(false);
    return;
  }

  wifi_promiscuous_pkt_t *pkt = (wifi_promiscuous_pkt_t *)buf;
  wifi_pkt_rx_ctrl_t ctrl = pkt->rx_ctrl;

  packet_counter++;

  FrameInfo frameInfo = analyzeFrame(pkt);
  if (!frameInfo.valid) {
    return;
  }
  if (frameInfo.isEapol) {
    num_EAPOL++;
  }

  bool saveRaw = rawCaptureEnabled();
  bool saveHandshake =
      handshakeCaptureEnabled() &&
      (frameInfo.isEapol ||
       (frameInfo.isBeacon && shouldSaveBeaconForHandshake(frameInfo.apAddr)));
  bool saveDeauth = deauthCaptureEnabled() && frameInfo.isDeauth;

  if (!saveRaw && !saveHandshake && !saveDeauth) {
    return;
  }

  wifi_promiscuous_pkt_t *copy = duplicatePacket(pkt, ctrl.sig_len);
  if (!copy) {
    return;
  }
  if (frameInfo.isBeacon && copy->rx_ctrl.sig_len >= 4) {
    copy->rx_ctrl.sig_len -= 4;
  }

  SnifferQueueItem item;
  item.packet = copy;
  uint64_t pktTimestamp = copy->rx_ctrl.timestamp;
  item.ts_sec = pktTimestamp / 1000000ULL;
  item.ts_usec = pktTimestamp % 1000000ULL;
  item.raw_len = ctrl.sig_len;
  if (type == WIFI_PKT_MGMT && item.raw_len >= 4) {
    item.raw_len -= 4;
  }
  item.type = type;
  item.isBeacon = frameInfo.isBeacon;
  item.isHandshakeFrame = frameInfo.isEapol;
  item.isDeauthFrame = frameInfo.isDeauth;
  item.saveRaw = saveRaw;
  item.saveHandshake = saveHandshake;
  item.saveDeauth = saveDeauth;
  copyMac(item.bssid, frameInfo.apAddr);
  String ssidLabel = frameInfo.ssid.length() == 0 ? "UNKNOWN" : frameInfo.ssid;
  copySsidToBuffer(ssidLabel, item.ssid, sizeof(item.ssid));

  BaseType_t taskWoken = pdFALSE;
  if (xQueueSendFromISR(snifferQueue, &item, &taskWoken) != pdTRUE) {
    releasePacketCopy(copy);
  } else if (taskWoken) {
    portYIELD_FROM_ISR();
  }
}

// esp_err_t event_handler(void *ctx, system_event_t *event){ return ESP_OK; }
void event_handler(void *arg, esp_event_base_t event_base, int32_t event_id,
                   void *event_data) {
  if (event_base == WIFI_EVENT) {
    switch (event_id) {
    case WIFI_EVENT_STA_START:
      // Ação para quando a estação WiFi inicia
      break;
      // Outros casos...
    }
  } else if (event_base == IP_EVENT) {
    switch (event_id) {
    case IP_EVENT_STA_GOT_IP:
      // Ação para quando a estação WiFi obtém um endereço IP
      break;
      // Outros casos...
    }
  }
}

void openFile(FS &Fs) {
  ensureDirectories(Fs);
  closeRawFile();
  filename = "/WillyPCAP/" + (String)FILENAME + String(rawFileIndex) + ".pcap";
  while (Fs.exists(filename)) {
    rawFileIndex++;
    filename =
        "/WillyPCAP/" + (String)FILENAME + String(rawFileIndex) + ".pcap";
  }
  if (lockFileMutex(pdMS_TO_TICKS(200))) {
    _pcap_file = Fs.open(filename, FILE_WRITE);
    rawFileOpen = _pcap_file && writeHeader(_pcap_file);
    unlockFileMutex();
    if (!rawFileOpen) {
      Serial.println("Fail opening the file");
    }
  }
}

// --- New helper implementations ---

static void cleanupStaleBeacons() {
  unsigned long now = millis();
  std::vector<BeaconList> toRemove;
  for (auto it = registeredBeacons.begin(); it != registeredBeacons.end();
       ++it) {
    uint64_t key = macToKey(it->MAC);
    auto lastIt = beaconLastSeen.find(key);
    if (lastIt == beaconLastSeen.end() ||
        (now - (unsigned long)lastIt->second) > BEACON_TIMEOUT_MS) {
      toRemove.push_back(*it);
    }
  }
  for (const auto &b : toRemove) {
    // erase by matching MAC bytes
    for (auto it = registeredBeacons.begin(); it != registeredBeacons.end();) {
      if (memcmp(it->MAC, b.MAC, 6) == 0) {
        it = registeredBeacons.erase(it);
      } else {
        ++it;
      }
    }
    uint64_t key = macToKey(b.MAC);
    beaconSsidCache.erase(key);
    beaconLastSeen.erase(key);
  }
}

static size_t countActiveBeaconsOnChannel(uint8_t channel) {
  unsigned long now = millis();
  size_t cnt = 0;
  for (const auto &b : registeredBeacons) {
    if (b.channel != channel)
      continue;
    uint64_t key = macToKey(b.MAC);
    auto it = beaconLastSeen.find(key);
    if (it != beaconLastSeen.end() &&
        (now - (unsigned long)it->second) <= BEACON_TIMEOUT_MS) {
      ++cnt;
    }
  }
  return cnt;
}

static std::vector<String> recentSsidsOnChannel(uint8_t channel,
                                                size_t maxItems) {
  std::vector<String> out;
  unsigned long now = millis();
  for (const auto &b : registeredBeacons) {
    if (b.channel != channel)
      continue;
    uint64_t key = macToKey(b.MAC);
    auto lastIt = beaconLastSeen.find(key);
    if (lastIt == beaconLastSeen.end() ||
        (now - (unsigned long)lastIt->second) > BEACON_TIMEOUT_MS)
      continue;
    auto ssidIt = beaconSsidCache.find(key);
    if (ssidIt == beaconSsidCache.end())
      continue;
    String ss = ssidIt->second;
    if (ss.length() == 0)
      continue;
    bool dup = false;
    for (auto &x : out)
      if (x == ss) {
        dup = true;
        break;
      }
    if (!dup) {
      out.push_back(ss);
      if (out.size() >= maxItems)
        break;
    }
  }
  return out;
}

//===== SETUP =====//
void sniffer_setup() {
  FS *Fs;
  int redraw = true;
  bool clearScreen = true;
  String FileSys = "LittleFS";
  bool deauth = false;
  unsigned long lastLittleFsCheck = 0;
  start_time = millis();
  drawMainBorderWithTitle("pcap sniffer");
  lastRedraw = millis();
  // closeSdCard();

  if (setupSdCard()) {
    Fs = &SD; // if SD is present and mounted, start writing on SD Card
    FileSys = "SD";
    isLittleFS = false;
  } else {
    Fs = &LittleFS; // if not, use the internal memory.
    isLittleFS = true;
  }

  rawFileIndex = 0;
  deauthFileIndex = 0;
  if (!sniffer_prepare_storage(Fs, !isLittleFS)) {
    displayError("Erro na fila do Sniffer", true);
    return;
  }

  SnifferMode startMode = sniffer_full_mode_available()
                              ? SnifferMode::Full
                              : SnifferMode::HandshakesOnly;
  sniffer_set_mode(startMode);

  displayTextLine("Sniffing Started");
  tft.setTextSize(FP);
  tft.setCursor(80, 100);

  sniffer_reset_handshake_cache(); // Need to clear to restart HS count
  registeredBeacons.clear();
  beaconSsidCache.clear();
  beaconLastSeen.clear(); // ensure starts empty

  /* setup wifi */
  ensureWifiPlatform();
  nvs_flash_init();
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

  wifi_config_t wifi_config;
  strcpy((char *)wifi_config.ap.ssid, "WillySniffer");
  strcpy((char *)wifi_config.ap.password, "WillyNet");
  wifi_config.ap.ssid_len = strlen("WillySniffer");
  wifi_config.ap.channel = 1;                   // Channel
  wifi_config.ap.authmode = WIFI_AUTH_WPA2_PSK; // auth mode
  wifi_config.ap.ssid_hidden = 1;       // 1 to hidden SSID, 0 to visivle
  wifi_config.ap.max_connection = 2;    // Max connections
  wifi_config.ap.beacon_interval = 100; // beacon interval in ms

  // Configura o modo AP
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
  ESP_ERROR_CHECK(esp_wifi_start());
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_promiscuous_rx_cb(sniffer);
  wifi_second_chan_t secondCh = (wifi_second_chan_t)NULL;
  esp_wifi_set_channel(all_wifi_channels[ch], secondCh);

  Serial.println("Sniffer started!");
  vTaskDelay(1000 / portTICK_RATE_MS);

  if (isLittleFS && !checkLittleFsSize()) {
    littleFsWasFull = true; // storage triggered exit
    goto Exit;
  }
  littleFsSpaceAvailable = !isLittleFS || checkLittleFsSizeNM();
  littleFsWasFull = !littleFsSpaceAvailable && isLittleFS;
  lastLittleFsCheck = millis();
  num_EAPOL = 0;
  num_HS = 0;
  num_PMKID = 0;
  pmkidSavedBssids.clear();
  packet_counter = 0;
  deauth_tmp = millis();
  // Prepare deauth frame for each AP record
  memcpy(deauth_frame, deauth_frame_default, sizeof(deauth_frame_default));
  // Main sniffer loop

  for (;;) {
    if (returnToMenu) {
      if (littleFsWasFull) {
        Serial.println("Not enough space on LittleFS");
        displayError("LittleFS Full", true);
      }
      break; // user exit or storage exit — either way stop loop
    }

    // Check for serial input to exit sniffer
    if (Serial.available()) {
      String input = Serial.readStringUntil('\n');
      input.trim();
      if (input.equalsIgnoreCase("exit") || input.equalsIgnoreCase("stop") ||
          input.equalsIgnoreCase("quit")) {
        Serial.println("Exiting sniffer via serial command");
        returnToMenu = true;
        break;
      }
    }

    unsigned long currentTime = millis();
    if (isLittleFS && (currentTime - lastLittleFsCheck) > 500) {
      littleFsSpaceAvailable = checkLittleFsSizeNM();
      if (!littleFsSpaceAvailable) {
        littleFsWasFull = true;
        returnToMenu = true;
      } else
        littleFsWasFull = false;
      lastLittleFsCheck = currentTime;
    }

    /* Channel Hopping */
    if (check(NextPress)) {
      esp_wifi_set_promiscuous(false);
      esp_wifi_set_promiscuous_rx_cb(nullptr);
      ch++; // increase channel
      if (ch >= sizeof(all_wifi_channels))
        ch = 0;
      wifi_second_chan_t secondCh = (wifi_second_chan_t)NULL;
      esp_wifi_set_channel(all_wifi_channels[ch], secondCh);
      redraw = true;
      vTaskDelay(50 / portTICK_RATE_MS);
      esp_wifi_set_promiscuous(true);
      esp_wifi_set_promiscuous_rx_cb(sniffer);
    }

    if (PrevPress) {
#if !defined(HAS_KEYBOARD) && !defined(HAS_ENCODER)
      LongPress = true;
      long _tmp = millis();
      while (PrevPress) {
        if (millis() - _tmp > 150)
          tft.drawArc(tftWidth / 2, tftHeight / 2, 25, 15, 0,
                      360 * (millis() - _tmp) / 700,
                      getColorVariation(willyConfig.priColor),
                      willyConfig.bgColor);
        vTaskDelay(10 / portTICK_RATE_MS);
      }
      if (millis() - _tmp > 700) { // longpress detected to exit
        returnToMenu = true;
        _pcap_file.close();
        break;
      }
#endif
      check(PrevPress);
      esp_wifi_set_promiscuous(false);
      esp_wifi_set_promiscuous_rx_cb(nullptr);

      if (ch == 0)
        ch = sizeof(all_wifi_channels) - 1;
      else
        ch--; // decrease channel
      wifi_second_chan_t secondCh = (wifi_second_chan_t)NULL;
      esp_wifi_set_channel(all_wifi_channels[ch], secondCh);
      redraw = true;
      vTaskDelay(50 / portTICK_PERIOD_MS);
      esp_wifi_set_promiscuous(true);
      esp_wifi_set_promiscuous_rx_cb(sniffer);
    }

#if defined(HAS_KEYBOARD) || defined(T_EMBED)
    // T-Embed has a different btn for Escape, different from StickCs that uses
    // Previous btn
    if (check(EscPress)) {
      returnToMenu = true;
      _pcap_file.close();
      break;
    }
#endif

    if (check(SelPress)) { // pressed ok - show menu
      options = {
          {"New File",
           [=]() {
             sniffer_wait_for_flush(1000);
             if (sniffer_get_mode() == SnifferMode::Full) {
               rawFileIndex++;
               openFile(*Fs);
             } else if (sniffer_get_mode() == SnifferMode::DeauthOnly) {
               deauthFileIndex++;
               openDeauthFile(*Fs);
             }
           }},
          {"Capture Mode",
           [&]() {
             std::vector<Option> modeOptions;
             if (sniffer_full_mode_available()) {
               modeOptions.push_back({"Full Sniff", [&]() {
                                        sniffer_set_mode(SnifferMode::Full);
                                      }});
             }
             modeOptions.push_back(
                 {"Only EAPOL/HS",
                  [&]() { sniffer_set_mode(SnifferMode::HandshakesOnly); }});
             modeOptions.push_back({"Sniff Deauth", [&]() {
                                      sniffer_set_mode(SnifferMode::DeauthOnly);
                                    }});
             loopOptions(modeOptions, MENU_TYPE_SUBMENU, "Capture Mode");
             redraw = true;
           }},
          {deauth ? "Disable deauth attack" : "Enable deauth attack",
           [&]() { deauth = !deauth; }},
          {"Reset Counters",
           [&]() {
             packet_counter = 0;
             num_EAPOL = 0;
             num_HS = 0;
             start_time = millis();
             beacon_frames = 0;
             registeredBeacons.clear();
             beaconSsidCache.clear();
             sniffer_reset_handshake_cache();
             deauth_tmp = millis();
           }},
          {"Exit Sniffer", [&]() { returnToMenu = true; }},
      };
      loopOptions(options);
      clearScreen = true;
    }

    // perform stale-beacon cleanup every 5s
    if ((currentTime - lastBeaconCleanup) > 5000) {
      cleanupStaleBeacons();
      lastBeaconCleanup = currentTime;
    }

    if (redraw) { // Redraw UI
      redraw = false;
      // calculate run time
      uint32_t runtime = (millis() - start_time) / 1000;

      if (returnToMenu)
        goto Exit;
      tft.drawPixel(0, 0, 0);
      drawMainBorderWithTitle("pcap sniffer",
                              clearScreen); // Clear Screen and redraw border
      clearScreen = false;
      tft.setTextSize(FP);
      tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
      String activeFile = "File: ";
      if (sniffer_get_mode() == SnifferMode::Full && rawCaptureEnabled()) {
        activeFile += FileSys + ":" + filename;
      } else if (sniffer_get_mode() == SnifferMode::DeauthOnly &&
                 deauthCaptureEnabled()) {
        activeFile += FileSys + ":" + deauthFilename;
      } else {
        activeFile += "handshake pcaps";
      }
      padprintln(activeFile);
      padprintln("Sniffer Mode: " + currentModeString());
      if (deauth) {
        tft.setTextColor(willyConfig.bgColor, willyConfig.priColor);
        padprintln("Deauth: in " +
                   String((DEAUTH_INTERVAL - (millis() - deauth_tmp)) / 1000) +
                   "s, total " + String(deauth_counter) + " pkts sent");
        tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);

      } else
        padprintln("Silent mode.");

      padprintln("Run time " + String(runtime / 60) + ":" +
                 String(runtime % 60));

      // New: show beacon counts and recent SSIDs
      size_t activeOnChannel =
          countActiveBeaconsOnChannel(all_wifi_channels[ch]);
      padprintln("Beacons " + String(beacon_frames) + " tot. /" +
                 String(registeredBeacons.size()) + " cached / ch " +
                 String(activeOnChannel) + " active");

      // show a short list of recent SSIDs on this channel (comma-separated)
      std::vector<String> recentSsids =
          recentSsidsOnChannel(all_wifi_channels[ch], 5);
      if (!recentSsids.empty()) {
        String s = "SSIDs: ";
        for (size_t i = 0; i < recentSsids.size(); ++i) {
          s += recentSsids[i];
          if (i + 1 < recentSsids.size())
            s += ", ";
        }
        padprintln(s);
      }

      // make a nice reverse video bar
      tft.setTextColor(willyConfig.bgColor, willyConfig.priColor);
      tft.drawRightString("Ch" +
                              String(all_wifi_channels[ch] < 10    ? "  "
                                     : all_wifi_channels[ch] < 100 ? " "
                                                                   : "") +
                              String(all_wifi_channels[ch]) + " (Next)",
                          tftWidth - 10, tftHeight - 18, 1);
      tft.drawString(" EAPOL: " + String(num_EAPOL) + " HS: " + String(num_HS) +
                         " PMKID: " + String(num_PMKID) + " ",
                     10, tftHeight - 18);
      tft.drawCentreString("Packets " + String(packet_counter), tftWidth / 2,
                           tftHeight - 26, 1);
    }

    if (currentTime - lastTime > 100)
      tft.drawPixel(0, 0, 0);

    if ((rawCaptureEnabled() || deauthCaptureEnabled()) &&
        currentTime - lastTime > 1000) {
      if (lockFileMutex(pdMS_TO_TICKS(50))) {
        if (rawCaptureEnabled()) {
          _pcap_file.flush();
        }
        if (deauthCaptureEnabled()) {
          _deauth_file.flush();
        }
        unlockFileMutex();
      }
      lastTime = currentTime; // update time
    }

    if (deauth && (millis() - deauth_tmp) > DEAUTH_INTERVAL) {
      bool deauth_sent = false;
      if (registeredBeacons.size() > 100) {
        registeredBeacons.clear();
        beaconSsidCache.clear();
        beaconLastSeen.clear();
      }
      Serial.println("<<---- Starting Deauthentication Process ---->>");
      for (auto registeredBeacon : registeredBeacons) {
        if (registeredBeacon.channel == ch) {
          memcpy(&ap_record.bssid, registeredBeacon.MAC, 6);
          wsl_bypasser_send_raw_frame(
              &ap_record,
              registeredBeacon
                  .channel); // writes the buffer with the information
          // ap_record compartilhado entre sniffer e wifi_atks - cuidado com concorrência
          send_raw_frame(deauth_frame, 26);
          deauth_sent = true;
          deauth_counter++;
          vTaskDelay(2 / portTICK_RATE_MS);
        }
      }

      if (deauth_sent) {
        // draw the message and start the timer
        tft.setTextSize(1);  // optional, keep consistent with your UI
        tft.setTextDatum(0); // optional: ensure text draws from top-left if
                             // using TFT_eSPI-like API
        tft.drawString("Deauth sent.", DEAUTH_MSG_X, DEAUTH_MSG_Y);
        deauth_displayed = true;
        deauth_display_ts = millis();
      }

      deauth_tmp = millis();
    }

    // clear the message after timeout so it disappears
    if (deauth_displayed && (millis() - deauth_display_ts) > DEAUTH_MSG_MS) {
      // erase the area where the message was (fill with background)
      tft.fillRect(DEAUTH_MSG_X, DEAUTH_MSG_Y, DEAUTH_MSG_W, DEAUTH_MSG_H,
                   DEAUTH_BG);
      deauth_displayed = false;
      // optionally force a redraw of other UI elements next cycle
      redraw = true;
    }

    if (millis() - lastRedraw > 1000) {
      redraw = true;
      lastRedraw = millis();
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
Exit:
  esp_wifi_set_promiscuous(false);
  esp_wifi_stop();
  esp_wifi_set_promiscuous_rx_cb(NULL);
  esp_wifi_deinit();
  sniffer_wait_for_flush(1000);
  closeRawFile();
  closeDeauthFile();
  wifiDisconnect();
  vTaskDelay(1 / portTICK_RATE_MS);
}

void setHandshakeSniffer() {
  esp_wifi_set_promiscuous_rx_cb(NULL);
  esp_wifi_set_promiscuous_rx_cb(sniffer);
}
