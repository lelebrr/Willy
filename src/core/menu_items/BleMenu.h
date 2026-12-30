#ifndef __BLE_MENU_H__
#define __BLE_MENU_H__

#include <MenuItemInterface.h>

class BleMenu : public MenuItemInterface {
public:
    BleMenu() : MenuItemInterface("Bluetooth") {}

    void optionsMenu(void);
    void drawIcon(float scale);
    bool hasTheme() { return willyConfig.theme.ble; }
    String themePath() { return willyConfig.theme.paths.ble; }

private:
    void configMenu(void);
    void hidMenu(void);
    void bleSpamGroupMenu(void);
    void setBleNameMenu(void);
};

#endif
