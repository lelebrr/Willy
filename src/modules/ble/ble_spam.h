#pragma once

#include <Arduino.h>
#include <NimBLEBeacon.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
// BLE spam payload protocols, shared so headless callers (e.g. the serial CLI)
// can trigger a single advertisement burst without the UI loop.
enum EBLEPayloadType { Microsoft, SourApple, AppleJuice, Samsung, Google };
void executeSpam(EBLEPayloadType type);

void aj_adv(int ble_choice);
void spamMenu();

void ibeacon(
    const char *DeviceName = "Willy iBeacon", const char *BEACON_UUID = "8ec76ea3-6668-48da-9866-75be8bc86f4d",
    int ManufacturerId = 0x4C00
);

#include "apple_spam.h"
