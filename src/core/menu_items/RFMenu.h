#ifndef __RF_MENU_H__
#define __RF_MENU_H__

#include <MenuItemInterface.h>

class RFMenu : public MenuItemInterface {
public:
    RFMenu() : MenuItemInterface("RF") {}

    void optionsMenu(void);
    void drawIcon(float scale);
    bool hasTheme() { return willyConfig.theme.rf; }
    String themePath() { return willyConfig.theme.paths.rf; }

private:
    void configMenu(void);
    void copyMenu(void);
    void spectrumMenu(void);
    void attacksMenu(void);
};

#endif
