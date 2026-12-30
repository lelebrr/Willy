#include "BleMenu.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/utils.h"
#include "modules/badusb_ble/ducky_typer.h"
#include "modules/ble/ble_common.h"
#include "modules/ble/ble_ninebot.h"
#include "modules/ble/ble_spam.h"
#include "modules/ble/advanced_ble_atks.h"
#include "modules/ble/gatt_explorer.h"
#include "modules/others/clicker.h"
#include <globals.h>

void BleMenu::optionsMenu() {
    options.clear();

    if (BLEConnected) {
        options.push_back({"Desconectar", [=]() {
                               // Check for active connections if possible before deinit
                               // In many ESP32 BLE implementations, deinit handles it,
                               // but it's good to ensure state is consistent.
                               BLEConnected = false;
#if defined(CONFIG_IDF_TARGET_ESP32C5)
                               esp_bt_controller_deinit();
#else
                               BLEDevice::deinit();
#endif
                               if (hid_ble) {
                                   delete hid_ble;
                                   hid_ble = nullptr;
                               }
                               if (_Ask_for_restart == 1) _Ask_for_restart = 2;
                           }});
    }


#if !defined(LITE_VERSION)
    options.push_back({"Escanear Bluetooth", ble_scan});
    options.push_back({"GATT Explorer", [=]() { gattExplorer(); }});
    options.push_back({"Detectores", bleSniffersMenu});
#endif
    options.push_back({"Teclado e Controle", [this]() { hidMenu(); }});
    options.push_back({"Spam", [this]() { bleSpamGroupMenu(); }});
#if !defined(LITE_VERSION)
    options.push_back({"Ataques Avancados", advancedBLEAtksMenu});
    options.push_back({"iBeacon", [=]() { ibeacon(); }});
    options.push_back({"Ninebot", [=]() { BLENinebot(); }});
#endif
    options.push_back({"Config", [this]() { configMenu(); }});
    addOptionToMainMenu();

    loopOptions(options, MENU_TYPE_SUBMENU, "Bluetooth");
}

void BleMenu::hidMenu() {
    options = {
        {"Comandos Midia",    [=]() { MediaCommands(hid_ble, true); } },
#if !defined(LITE_VERSION)
        {"Apresentador",      [=]() { PresenterMode(hid_ble, true); } },
        {"Teclado Bluetooth", [=]() { ducky_keyboard(hid_ble, true); }},
        {"Bad BLE",           [=]() { ducky_setup(hid_ble, true); }   },
#endif
#ifdef USB_as_HID // clicker.cpp is only built with USB HID
        {"Clicker BLE",       bleClickerSetup                         },
#endif
        {"Voltar",            [this]() { optionsMenu(); }             },
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Teclado e Controle");
}

void BleMenu::bleSpamGroupMenu() {
    options = {
        {"Spam por Sistema",  [=]() { spamMenu(); }      },
#if !defined(LITE_VERSION)
        {"Spam por Servico",  bleSpamMenu                },
#endif
        {"Voltar",            [this]() { optionsMenu(); }},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Spam Bluetooth");
}

void BleMenu::configMenu() {
    options = {
        {"Nome Bluetooth", [this]() { setBleNameMenu(); }},
        {"Voltar",     [this]() { optionsMenu(); }   },
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Config BLE");
}

void BleMenu::drawIcon(float scale) {
    clearIconArea();

    int lineWidth = scale * 5;
    int iconW = scale * 36;
    int iconH = scale * 60;
    int radius = scale * 5;
    int deltaRadius = scale * 10;

    if (iconW % 2 != 0) iconW++;
    if (iconH % 4 != 0) iconH += 4 - (iconH % 4);

    tft.drawWideLine(
        iconCenterX,
        iconCenterY + iconH / 4,
        iconCenterX - iconW,
        iconCenterY - iconH / 4,
        lineWidth,
        willyConfig.priColor,
        willyConfig.priColor
    );
    tft.drawWideLine(
        iconCenterX,
        iconCenterY - iconH / 4,
        iconCenterX - iconW,
        iconCenterY + iconH / 4,
        lineWidth,
        willyConfig.priColor,
        willyConfig.priColor
    );
    tft.drawWideLine(
        iconCenterX,
        iconCenterY + iconH / 4,
        iconCenterX - iconW / 2,
        iconCenterY + iconH / 2,
        lineWidth,
        willyConfig.priColor,
        willyConfig.priColor
    );
    tft.drawWideLine(
        iconCenterX,
        iconCenterY - iconH / 4,
        iconCenterX - iconW / 2,
        iconCenterY - iconH / 2,
        lineWidth,
        willyConfig.priColor,
        willyConfig.priColor
    );

    tft.drawWideLine(
        iconCenterX - iconW / 2,
        iconCenterY - iconH / 2,
        iconCenterX - iconW / 2,
        iconCenterY + iconH / 2,
        lineWidth,
        willyConfig.priColor,
        willyConfig.priColor
    );

    tft.drawArc(
        iconCenterX,
        iconCenterY,
        2.5 * radius,
        2 * radius,
        210,
        330,
        willyConfig.priColor,
        willyConfig.bgColor
    );
    tft.drawArc(
        iconCenterX,
        iconCenterY,
        2.5 * radius + deltaRadius,
        2 * radius + deltaRadius,
        210,
        330,
        willyConfig.priColor,
        willyConfig.bgColor
    );
    tft.drawArc(
        iconCenterX,
        iconCenterY,
        2.5 * radius + 2 * deltaRadius,
        2 * radius + 2 * deltaRadius,
        210,
        330,
        willyConfig.priColor,
        willyConfig.bgColor
    );
}

/*********************************************************************
**  Function: setBleNameMenu
**  Handles Menu to set BLE Gap Name
**********************************************************************/
void BleMenu::setBleNameMenu() {
    const String defaultBleName = "Keyboard_" + String((uint8_t)(ESP.getEfuseMac() >> 32), HEX);

    const bool isDefault = willyConfigPins.bleName == defaultBleName;

    options = {
        {"Padrao", [=]() { willyConfigPins.setBleName(defaultBleName); }, isDefault },
        {"Custom",
         [=]() {
             String newBleName = keyboard(willyConfigPins.bleName, 30, "Nome Disp BLE:");
             if (newBleName != "\x1B") {
                 if (newBleName.length() > 0 && newBleName.length() <= 30) {
                     willyConfigPins.setBleName(newBleName);
                 } else if (newBleName.isEmpty()) {
                     displayError("Nome BLE nao pode ser vazio", true);
                 } else {
                     displayError("Nome BLE muito longo (max 30)", true);
                 }
             }

         },                                                                !isDefault},
    };
    addOptionToMainMenu();

    loopOptions(options, isDefault ? 0 : 1);
}
