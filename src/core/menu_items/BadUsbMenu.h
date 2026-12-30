#ifndef __BADUSB_MENU_H__
#define __BADUSB_MENU_H__

#include <MenuItemInterface.h>

class BadUsbMenu : public MenuItemInterface {
public:
    BadUsbMenu() : MenuItemInterface("BadUSB") {}

    void optionsMenu(void);
    void drawIcon(float scale);
    bool hasTheme() { return false; }
    String themePath() { return ""; }
};

#endif
