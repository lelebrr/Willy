#include "gatt_explorer.h"
#include "ble_common.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/utils.h"
#include <globals.h>

#if __has_include(<NimBLEExtAdvertising.h>)
#define NIMBLE_V2_PLUS 1
#endif

#define GATT_READ_DELAY 2000 // ms de feedback de leitura na tela

#ifdef NIMBLE_V2_PLUS

// Shortens a 128-bit UUID to its 16-bit form when it belongs to the Bluetooth
// base range, so the list stays readable.
static String shortUuid(const NimBLEUUID &uuid) {
  String full = String(uuid.toString().c_str());
  if (full.length() == 36 && full.endsWith("-0000-1000-8000-00805f9b34fb")) {
    return full.substring(4, 8); // the 16-bit part
  }
  return full;
}

static String charProps(const NimBLERemoteCharacteristic *ch) {
  String p = "";
  if (ch->canRead()) p += "R";
  if (ch->canWrite() || ch->canWriteNoResponse()) p += "W";
  if (ch->canNotify()) p += "N";
  if (ch->canIndicate()) p += "I";
  if (p.length() == 0) p = "-";
  return p;
}

// Reads a readable characteristic and shows value as hex + ASCII.
static void showCharValue(NimBLERemoteCharacteristic *ch) {
  drawMainBorderWithTitle("Leitura GATT");
  padprintln("");
  padprintln("UUID: " + shortUuid(ch->getUUID()));

  if (!ch->canRead()) {
    padprintln("");
    padprintln("Caracteristica nao legivel.");
    delay(GATT_READ_DELAY);
    return;
  }

  NimBLEAttValue val = ch->readValue();
  const uint8_t *data = val.data();
  size_t n = val.length();

  padprintln("Tam: " + String((int)n) + " bytes");
  padprintln("");

  String hex = "";
  String ascii = "";
  static const char hx[] = "0123456789ABCDEF";
  for (size_t i = 0; i < n && i < 64; i++) {
    hex += hx[data[i] >> 4];
    hex += hx[data[i] & 0x0F];
    hex += ' ';
    ascii += (data[i] >= 32 && data[i] < 127) ? (char)data[i] : '.';
  }
  padprintln("HEX:");
  padprintln(hex);
  padprintln("");
  padprintln("ASCII:");
  padprintln(ascii);
  padprintln("");
  padprintln("Qualquer tecla: voltar");

  while (!check(AnyKeyPress) && !check(EscPress)) {
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}

// Connects to a device, lists services + characteristics as a menu, reads
// values on select. Disconnects when the user goes back.
static void exploreDevice(const NimBLEAddress &address) {
  drawMainBorder();
  displayTextLine("Conectando...");

  NimBLEClient *client = NimBLEDevice::createClient();
  if (!client->connect(address)) {
    displayError("Falha ao conectar", true);
    NimBLEDevice::deleteClient(client);
    return;
  }

  displayTextLine("Lendo servicos...");
  const std::vector<NimBLERemoteService *> &services = client->getServices(true);

  std::vector<Option> charOptions;
  for (auto *svc : services) {
    for (auto *ch : svc->getCharacteristics(true)) {
      String label = shortUuid(ch->getUUID()) + " [" + charProps(ch) + "]";
      NimBLERemoteCharacteristic *chPtr = ch;
      charOptions.push_back({label.c_str(), [chPtr]() { showCharValue(chPtr); }});
    }
  }

  if (charOptions.empty()) {
    displayError("Nenhuma caracteristica", true);
  } else {
    charOptions.push_back({"Desconectar", []() { returnToMenu = true; }});
    String title = "GATT: " + String((int)charOptions.size() - 1) + " chars";
    loopOptions(charOptions, MENU_TYPE_SUBMENU, title.c_str());
  }

  if (client->isConnected()) client->disconnect();
  NimBLEDevice::deleteClient(client);
}

void gattExplorer() {
  displayTextLine("Escaneando BLE...");

  NimBLEDevice::init("");
  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(SCAN_INT);
  scan->setWindow(SCAN_WINDOW);

  NimBLEScanResults found = scan->getResults(scanTime * 1000, false);

  int count = found.getCount();
  if (count == 0) {
    displayError("Nenhum dispositivo", true);
    scan->clearResults();
    return;
  }

  std::vector<Option> devOptions;
  for (int i = 0; i < count; i++) {
    const NimBLEAdvertisedDevice *d = found.getDevice(i);
    NimBLEAddress addr = d->getAddress();
    String name = d->getName().length() ? String(d->getName().c_str())
                                         : String(addr.toString().c_str());
    name += " (" + String(d->getRSSI()) + ")";
    devOptions.push_back({name.c_str(), [addr]() { exploreDevice(addr); }});
  }
  devOptions.push_back({"Voltar", []() { returnToMenu = true; }});

  loopOptions(devOptions, MENU_TYPE_SUBMENU, "GATT Explorer");
  scan->clearResults();
}

#else // NimBLE v1 fallback

void gattExplorer() {
  displayError("Requer NimBLE v2", true);
}

#endif
