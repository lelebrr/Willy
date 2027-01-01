/**
 * @file ir_remote.h
 * @brief Controles prontos: TV, ar-condicionado, universal pelos arquivos .ir e repetidor.
 */
#ifndef __IR_REMOTE_H__
#define __IR_REMOTE_H__

#include "ir_codec.h"

struct IRTvButton {
    const char *name;
    uint16_t command;
};

// Codes checked against the .ir captures in sd_files/infrared/TVs
struct IRTvBrand {
    const char *name;
    const char *protocol; // Flipper name
    uint32_t address;
    uint16_t commands[7]; // same order as IR_TV_BUTTONS
    uint16_t total;       // how many commands the protocol has

    // The nth command of the protocol, in the format its command field uses
    uint16_t command(uint16_t n) const;
    bool frame(uint16_t command, IRFrame &f) const { return irEncodeFlipper(protocol, address, command, f); }
};

enum { IR_TV_POWER, IR_TV_VOL_UP, IR_TV_VOL_DOWN, IR_TV_MUTE, IR_TV_CH_UP, IR_TV_CH_DOWN, IR_TV_INPUT };

extern const IRTvBrand IR_TV_BRANDS[];
extern const size_t IR_TV_BRAND_COUNT;
// Menu to choose one. nullptr when the person leaves
const IRTvBrand *chooseTvBrand();

void irTvRemote();
void irAcRemote();
void irUniversalRemote();
void irRepeater();

#endif
