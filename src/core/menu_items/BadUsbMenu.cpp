#include "BadUsbMenu.h"
#include "core/display.h"
#include "core/settings.h"
#include "core/utils.h"
#include "modules/badusb_ble/ducky_typer.h"
#include "modules/others/clicker.h"
#ifdef USB_as_HID
#include "modules/badusb_ble/advanced_usb_attacks.h"
#endif

void BadUsbMenu::optionsMenu() {
    options = {
#ifndef LITE_VERSION
        {"BadUSB",          [=]() { ducky_setup(hid_usb, false); }   },
        {"Teclado USB",     [=]() { ducky_keyboard(hid_usb, false); }},
#endif
#ifdef USB_as_HID
        {"Clicker USB",     clicker_setup                            },
        {"Atks Avancados",  advancedUsbAtksMenu                      },
#endif
#ifndef LITE_VERSION
        {"Config",          setBadUSBBLEMenu                         },
#endif
    };
    addOptionToMainMenu();

    loopOptions(options, MENU_TYPE_SUBMENU, "BadUSB");
}

void BadUsbMenu::drawIcon(float scale) {
    clearIconArea();
    int bodyW = scale * 40;
    int bodyH = scale * 30;
    int plugW = scale * 20;
    int plugH = scale * 18;
    int pin = scale * 4;
    int x = iconCenterX - (bodyW + plugW) / 2;

    // USB stick: body, plug and its two contacts
    tft.fillRoundRect(x, iconCenterY - bodyH / 2, bodyW, bodyH, pin, willyConfig.priColor);
    tft.drawRect(x + bodyW, iconCenterY - plugH / 2, plugW, plugH, willyConfig.priColor);
    tft.fillRect(x + bodyW + plugW / 2, iconCenterY - plugH / 4 - pin / 2, pin, pin, willyConfig.priColor);
    tft.fillRect(x + bodyW + plugW / 2, iconCenterY + plugH / 4 - pin / 2, pin, pin, willyConfig.priColor);
}
