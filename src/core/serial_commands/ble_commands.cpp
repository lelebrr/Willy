#include "ble_commands.h"
#include "modules/ble/ble_common.h"
#include "modules/ble/ble_spam.h"
#include <globals.h>

#if __has_include(<NimBLEExtAdvertising.h>)
#define NIMBLE_V2_PLUS 1
#endif

// Headless BLE scan over Serial: lists advertising devices with name, address,
// RSSI and advertised services. Mirrors the GUI "Escanear Bluetooth" without
// needing the display.
uint32_t bleScanCallback(cmd *c) {
  Command cmd(c);
  (void)cmd;

  serialDevice->println("Escaneando dispositivos BLE...");
  BLEDevice::init("");
  BLEScan *scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(SCAN_INT);
  scan->setWindow(SCAN_WINDOW);

#ifdef NIMBLE_V2_PLUS
  BLEScanResults found = scan->getResults(scanTime * 1000, false);
#else
  BLEScanResults found = scan->start(scanTime, false);
#endif

  int count = found.getCount();
  if (count == 0) {
    serialDevice->println("Nenhum dispositivo encontrado.");
  } else {
    serialDevice->printf("%d dispositivos:\n", count);
    for (int i = 0; i < count; i++) {
#ifdef NIMBLE_V2_PLUS
      const NimBLEAdvertisedDevice *d = found.getDevice(i);
      String name = d->getName().length() ? String(d->getName().c_str()) : "(sem nome)";
      serialDevice->printf("%2d) %-24s %s %4ddBm\n", i + 1, name.c_str(),
                           d->getAddress().toString().c_str(), d->getRSSI());
#else
      NimBLEAdvertisedDevice d = found.getDevice(i);
      String name = d.getName().length() ? String(d.getName().c_str()) : "(sem nome)";
      serialDevice->printf("%2d) %-24s %s %4ddBm\n", i + 1, name.c_str(),
                           d.getAddress().toString().c_str(), d.getRSSI());
#endif
    }
  }
  scan->clearResults();
  return true;
}

// Headless BLE advertisement spam: `blespam [count]`. Cycles through the known
// payload protocols. For authorized testing only. Each burst re-inits BLE, so
// this ends by leaving the controller de-initialised.
uint32_t bleSpamCallback(cmd *c) {
  Command cmd(c);
  int count = cmd.getArgument("count").getValue().toInt();
  if (count <= 0 || count > 2000)
    count = 50;

  const EBLEPayloadType protocols[] = {Google, Samsung, Microsoft, SourApple,
                                       AppleJuice};
  serialDevice->printf("BLE spam: %d bursts (ESC no console nao para)\n", count);
  for (int i = 0; i < count; i++) {
    executeSpam(protocols[i % 5]);
  }
  serialDevice->println("BLE spam concluido.");
  return true;
}

void createBleCommands(SimpleCLI *cli) {
#if !defined(LITE_VERSION)
  Command bleScanCmd = cli->addCommand("blescan", bleScanCallback);

  Command bleSpamCmd = cli->addCommand("blespam", bleSpamCallback);
  bleSpamCmd.addPosArg("count", "50");
#endif
}
