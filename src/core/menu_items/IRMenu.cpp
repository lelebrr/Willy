#include "IRMenu.h"
#include "core/display.h"
#include "core/settings.h"
#include "core/utils.h"
#include "core/mykeyboard.h"
#include "modules/ir/TV-B-Gone.h"
#include "modules/ir/custom_ir.h"
#include "modules/ir/ir_jammer.h"
#include "modules/ir/ir_read.h"
#include "modules/ir/advanced_ir_atks.h"
#include "modules/ir/ir_config.h"
#include "modules/ir/ir_remote.h"
#include "modules/ir/ir_utils.h"

void IRMenu::optionsMenu() {
#if defined(ARDUINO_M5STICK_S3)
    bool prevPower = M5.Power.getExtOutput();
    M5.Power.setExtOutput(true); // ENABLE 5V OUTPUT
#endif
    options = {
        {"TV-B-Gone", StartTvBGone              },
        {"Controle de TV", irTvRemote           },
#if !defined(LITE_VERSION)
        {"Controle de Ar", irAcRemote           },
#endif
        {"Universal (SD)", irUniversalRemote    },
        {"IR Custom", otherIRcodes              },
        {"Ler IR",   [=]() { IrRead(); }       },
        {"Repetidor IR", irRepeater             },
#if !defined(LITE_VERSION)
        {"Jammer IR", startIrJammer             }, // Simple frequency-adjustable jammer
        {"Ferramentas Avancadas", advancedIRAtksMenu},
#endif
        {"Config",    [this]() { configMenu(); }},
    };
    addOptionToMainMenu();

    String txt = "Infravermelho";
    txt += " Tx: " + String(willyConfigPins.irTx) + " Rx: " + String(willyConfigPins.irRx) +
           " Rpts: " + String(willyConfigPins.irTxRepeats);
    loopOptions(options, MENU_TYPE_SUBMENU, txt.c_str());
#if defined(ARDUINO_M5STICK_S3)
    M5.Power.setExtOutput(prevPower);
#endif
}

void IRMenu::configMenu() {
    options = {
        {"Modo de Operacao", [this]() { modeMenu(); }                     },
        {"Modulo IR",        [this]() { moduleMenu(); }                   },
        {"Pino IR TX",       []() { gsetIrTxPin(true); irForgetModule(); }},
        {"Pino IR RX",       []() { gsetIrRxPin(true); irForgetModule(); }},
        {"Repeticoes IR TX", setIrTxRepeats                               },
        {"Voltar",           [this]() { optionsMenu(); }                  },
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Config IR");
}

void IRMenu::moduleMenu() {
    IRConfig &irConfig = irConfiguration();
    auto choose = [&irConfig](IRModule module) {
        return [&irConfig, module]() {
            irConfig.module = module;
            irConfig.save();
            irForgetModule();
            displaySuccess(irUsesYsModule() ? "YS-IRTM (so NEC)" : "LED + receptor", true);
        };
    };
    options = {
        {String("Detectar"),         choose(IR_MODULE_AUTO), irConfig.module == IR_MODULE_AUTO},
        {String("LED + receptor"),   choose(IR_MODULE_LED),  irConfig.module == IR_MODULE_LED },
        {String("YS-IRTM (serial)"), choose(IR_MODULE_YS),   irConfig.module == IR_MODULE_YS  },
    };
    loopOptions(options, MENU_TYPE_SUBMENU, "Modulo IR");
}

void IRMenu::modeMenu() {
    IRConfig &irConfig = irConfiguration();
    int idx = (irConfig.mode == IR_MODE_STANDARD) ? 0 : 1;

    options = {
        {"Padrao (do protocolo)", [&]() {
            irConfig.mode = IR_MODE_STANDARD; // the advanced settings stay saved
            irConfig.save();
            displaySuccess("Modo Padrao selecionado", true);
        }, irConfig.mode == IR_MODE_STANDARD},
        {"Avancado",        [&]() {
            irConfig.mode = IR_MODE_ADVANCED;
            irConfig.save();
            advancedConfigMenu();
        }, irConfig.mode == IR_MODE_ADVANCED},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Modo IR", idx);
}

void IRMenu::advancedConfigMenu() {
    int idx = 0;
    bool back = false;
    while (!back && idx >= 0) { // comes back here after each setting
        options = {
            {"Frequencia",    [this]() { frequencyMenu(); }  },
            {"Duty Cycle",    [this]() { dutyCycleMenu(); }  },
            {"Preamble",      [this]() { preambleMenu(); }   },
            {"Filtro Ruido",  [this]() { noiseFilterMenu(); }},
            {"Modo Potencia", [this]() { powerModeMenu(); }  },
            {"Voltar",        [&back]() { back = true; }     },
        };
        idx = loopOptions(options, MENU_TYPE_SUBMENU, "Config Avancada", idx);
    }
}

void IRMenu::frequencyMenu() {
    IRConfig &irConfig = irConfiguration();
    int idx = 0;
    if (irConfig.frequency == IR_FREQ_36KHZ) idx = 1;
    else if (irConfig.frequency == IR_FREQ_38KHZ) idx = 2;
    else if (irConfig.frequency == IR_FREQ_40KHZ) idx = 3;
    else if (irConfig.frequency == IR_FREQ_CUSTOM) idx = 4;

    options = {
        {"Do protocolo",      [&]() { irConfig.frequency = IR_FREQ_AUTO; }, irConfig.frequency == IR_FREQ_AUTO},
        {"36 kHz",            [&]() { irConfig.frequency = IR_FREQ_36KHZ; }, irConfig.frequency == IR_FREQ_36KHZ},
        {"38 kHz",            [&]() { irConfig.frequency = IR_FREQ_38KHZ; }, irConfig.frequency == IR_FREQ_38KHZ},
        {"40 kHz",            [&]() { irConfig.frequency = IR_FREQ_40KHZ; }, irConfig.frequency == IR_FREQ_40KHZ},
        {"Customizado",       [&]() {
            String freqStr = num_keyboard(String(irConfig.customFrequencyHz), 6, "Frequencia (Hz):");
            if (freqStr != "\x1B" && freqStr.length() > 0) {
                int hz = freqStr.toInt();
                if (hz >= 30000 && hz <= 60000) {
                    irConfig.customFrequencyHz = hz;
                    irConfig.frequency = IR_FREQ_CUSTOM;
                } else {
                    displayError("Valor deve ser 30000-60000 Hz", true);
                }
            }
        }, irConfig.frequency == IR_FREQ_CUSTOM},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Frequencia Modulacao", idx);
    irConfig.save();
}

void IRMenu::dutyCycleMenu() {
    IRConfig &irConfig = irConfiguration();
    int idx = 0;
    if (irConfig.dutyCycle == IR_DUTY_33_PERCENT) idx = 1;
    else if (irConfig.dutyCycle == IR_DUTY_50_PERCENT) idx = 2;
    else if (irConfig.dutyCycle == IR_DUTY_CUSTOM) idx = 3;

    options = {
        {"Do protocolo",      [&]() { irConfig.dutyCycle = IR_DUTY_AUTO; }, irConfig.dutyCycle == IR_DUTY_AUTO},
        {"33%",               [&]() { irConfig.dutyCycle = IR_DUTY_33_PERCENT; }, irConfig.dutyCycle == IR_DUTY_33_PERCENT},
        {"50% (Max Pot)",     [&]() { irConfig.dutyCycle = IR_DUTY_50_PERCENT; }, irConfig.dutyCycle == IR_DUTY_50_PERCENT},
        {"Customizado",       [&]() {
            String dutyStr = num_keyboard(String(irConfig.customDutyCycle), 3, "Duty Cycle (%):");
            if (dutyStr != "\x1B" && dutyStr.length() > 0) {
                int duty = dutyStr.toInt();
                if (duty >= 10 && duty <= 90) {
                    irConfig.customDutyCycle = duty;
                    irConfig.dutyCycle = IR_DUTY_CUSTOM;
                } else {
                    displayError("Valor deve ser 10-90%", true);
                }
            }
        }, irConfig.dutyCycle == IR_DUTY_CUSTOM},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Duty Cycle", idx);
    irConfig.save();
}

void IRMenu::preambleMenu() {
    IRConfig &irConfig = irConfiguration();
    int idx = (int)irConfig.preambleMode;

    options = {
        {"Padrao",            [&]() { irConfig.preambleMode = IR_PREAMBLE_STANDARD; }, irConfig.preambleMode == IR_PREAMBLE_STANDARD},
        {"Longo (1 pulso)",   [&]() { irConfig.preambleMode = IR_PREAMBLE_LONG; }, irConfig.preambleMode == IR_PREAMBLE_LONG},
        {"Extra (3 pulsos)",  [&]() { irConfig.preambleMode = IR_PREAMBLE_EXTRA_LONG; }, irConfig.preambleMode == IR_PREAMBLE_EXTRA_LONG},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Preamble", idx);
    irConfig.save();
}

void IRMenu::noiseFilterMenu() {
    IRConfig &irConfig = irConfiguration();
    int idx = (int)irConfig.noiseFilter;

    options = {
        {"Desativado",        [&]() { irConfig.noiseFilter = IR_FILTER_OFF; }, irConfig.noiseFilter == IR_FILTER_OFF},
        {"Leve",              [&]() { irConfig.noiseFilter = IR_FILTER_LIGHT; }, irConfig.noiseFilter == IR_FILTER_LIGHT},
        {"Medio",             [&]() { irConfig.noiseFilter = IR_FILTER_MEDIUM; }, irConfig.noiseFilter == IR_FILTER_MEDIUM},
        {"Agressivo",         [&]() { irConfig.noiseFilter = IR_FILTER_AGGRESSIVE; }, irConfig.noiseFilter == IR_FILTER_AGGRESSIVE},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Filtro Ruido", idx);
    irConfig.save();
}

void IRMenu::powerModeMenu() {
    IRConfig &irConfig = irConfiguration();
    int idx = (int)irConfig.powerMode;

    options = {
        {"Normal",            [&]() { irConfig.powerMode = IR_POWER_NORMAL; }, irConfig.powerMode == IR_POWER_NORMAL},
        {"Alto (+alcance)",   [&]() { irConfig.powerMode = IR_POWER_HIGH; }, irConfig.powerMode == IR_POWER_HIGH},
        {"Boost (Max)",       [&]() {
            displayWarning("Cuidado: pode superaquecer LED", true);
            irConfig.powerMode = IR_POWER_BOOST;
        }, irConfig.powerMode == IR_POWER_BOOST},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Modo Potencia", idx);
    irConfig.save();
}

void IRMenu::drawIcon(float scale) {
    clearIconArea();
    int iconSize = scale * 60;
    int radius = scale * 7;
    int deltaRadius = scale * 10;

    if (iconSize % 2 != 0) iconSize++;

    tft.fillRect(
        iconCenterX - iconSize / 2, iconCenterY - iconSize / 2, iconSize / 6, iconSize, willyConfig.priColor
    );
    tft.fillRect(
        iconCenterX - iconSize / 3,
        iconCenterY - iconSize / 3,
        iconSize / 6,
        2 * iconSize / 3,
        willyConfig.priColor
    );

    tft.drawCircle(iconCenterX - iconSize / 6, iconCenterY, radius, willyConfig.priColor);

    tft.drawArc(
        iconCenterX - iconSize / 6,
        iconCenterY,
        2.5 * radius,
        2 * radius,
        220,
        320,
        willyConfig.priColor,
        willyConfig.bgColor
    );
    tft.drawArc(
        iconCenterX - iconSize / 6,
        iconCenterY,
        2.5 * radius + deltaRadius,
        2 * radius + deltaRadius,
        220,
        320,
        willyConfig.priColor,
        willyConfig.bgColor
    );
    tft.drawArc(
        iconCenterX - iconSize / 6,
        iconCenterY,
        2.5 * radius + 2 * deltaRadius,
        2 * radius + 2 * deltaRadius,
        220,
        320,
        willyConfig.priColor,
        willyConfig.bgColor
    );
}
