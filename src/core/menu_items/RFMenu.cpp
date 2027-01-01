#include "RFMenu.h"
#include "core/display.h"
#include "core/settings.h"
#include "core/utils.h"
#include "modules/rf/record.h"
#include "modules/rf/rf_bruteforce.h"
#include "modules/rf/rf_listen.h"
#include "modules/rf/rf_scan.h"
#include "modules/rf/rf_send.h"
#include "modules/rf/rf_spectrum.h"
#include "modules/rf/rf_waterfall.h"
#include "modules/rf/rf_advanced_atks.h"

void RFMenu::optionsMenu() {
    options = {
        {"Ler, Copiar e Enviar", [this]() { copyMenu(); }    },
        {"Espectro",             [this]() { spectrumMenu(); }},
#if !defined(LITE_VERSION)
        {"Ataques",              [this]() { attacksMenu(); } },
#endif
        {"Config",               [this]() { configMenu(); }  },
    };
    addOptionToMainMenu();

    delay(200);
    String txt = "Radio Frequencia";
    if (willyConfigPins.rfModule == CC1101_SPI_MODULE) txt += " (CC1101)"; // Indicates if CC1101 is connected
    else txt += " Tx: " + String(willyConfigPins.rfTx) + " Rx: " + String(willyConfigPins.rfRx);

    loopOptions(options, MENU_TYPE_SUBMENU, txt.c_str());
}

void RFMenu::copyMenu() {
    options = {
        {"Escanear/Copiar",      [=]() { RFScan(); }       },
#if !defined(LITE_VERSION)
        {"Gravar RAW",           rf_raw_record             }, // Pablo-Ortiz-Lopez
        {"SubGHz Personalizado", sendCustomRF              },
#endif
        {"Voltar",               [this]() { optionsMenu(); }},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Ler, Copiar e Enviar");
}

void RFMenu::spectrumMenu() {
    options = {
        {"Espectro",       rf_spectrum                        },
#if !defined(LITE_VERSION)
        {"Espectro RSSI",  rf_CC1101_rssi                     }, // @Pirata
        {"Espectro OndaQ", rf_SquareWave                      }, // @Pirata
        {"Espectrograma",  rf_waterfall                       }, // dev_eclipse
        {"Spectrum Lock",  [=]() { SpectrumTargetLock(); }    },
#if (defined(BUZZ_PIN) || defined(HAS_NS4168_SPKR) || defined(CYD)) && defined(RF_LISTEN_H)
        {"Ouvir",          rf_listen                          }, // dev_eclipse
#endif
#endif
        {"Voltar",         [this]() { optionsMenu(); }        },
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Espectro");
}

#if !defined(LITE_VERSION)
void RFMenu::attacksMenu() {
    options = {
        {"Força Bruta",         rf_bruteforce                              },
        {"Garage Brute P2262",  [=]() { PredictiveGarageBrute(); }         },
        {"Stealth L.P. Beacon", [=]() { StealthLowPowerExfilBeacon(); }    },
        {"Coord. Replay Seq",   [=]() { MultiDeviceCoordinatedReplay(); }  },
        {"Smart Fuzzer",        [=]() { ProtocolFuzzerSmart(); }           },
        {"Alarm Trigger",       [=]() { FalseAlarmTriggerLoop(); }         },
        {"Rolling Learner",     [=]() { RollingCodeLearnerReplay(); }      },
        {"Sensor Drain Flood",  [=]() { SensorBatteryDrainFlood(); }       },
        fakeOption("TPMS Spoof"),
        fakeOption("Jammer Intermitente"),
        fakeOption("Jammer Contínuo"),
        fakeOption("Jammer Hopper"),
        {"Voltar",              [this]() { optionsMenu(); }                },
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Ataques RF");
}
#endif

void RFMenu::configMenu() {
    options = {
        {"Pino RF TX", lambdaHelper(gsetRfTxPin, true)},
        {"Pino RF RX", lambdaHelper(gsetRfRxPin, true)},
        {"Modulo RF", setRFModuleMenu},
        {"Frequencia RF", setRFFreqMenu},
        {"Voltar", [this]() { optionsMenu(); }},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Config RF");
}

void RFMenu::drawIcon(float scale) {
    clearIconArea();
    int radius = scale * 7;
    int deltaRadius = scale * 10;
    int triangleSize = scale * 30;

    if (triangleSize % 2 != 0) triangleSize++;

    // Body
    tft.fillCircle(iconCenterX, iconCenterY - radius, radius, willyConfig.priColor);
    tft.fillTriangle(
        iconCenterX,
        iconCenterY,
        iconCenterX - triangleSize / 2,
        iconCenterY + triangleSize,
        iconCenterX + triangleSize / 2,
        iconCenterY + triangleSize,
        willyConfig.priColor
    );

    // Left Arcs
    tft.drawArc(
        iconCenterX,
        iconCenterY - radius,
        2.5 * radius,
        2 * radius,
        40,
        140,
        willyConfig.priColor,
        willyConfig.bgColor
    );
    tft.drawArc(
        iconCenterX,
        iconCenterY - radius,
        2.5 * radius + deltaRadius,
        2 * radius + deltaRadius,
        40,
        140,
        willyConfig.priColor,
        willyConfig.bgColor
    );
    tft.drawArc(
        iconCenterX,
        iconCenterY - radius,
        2.5 * radius + 2 * deltaRadius,
        2 * radius + 2 * deltaRadius,
        40,
        140,
        willyConfig.priColor,
        willyConfig.bgColor
    );

    // Right Arcs
    tft.drawArc(
        iconCenterX,
        iconCenterY - radius,
        2.5 * radius,
        2 * radius,
        220,
        320,
        willyConfig.priColor,
        willyConfig.bgColor
    );
    tft.drawArc(
        iconCenterX,
        iconCenterY - radius,
        2.5 * radius + deltaRadius,
        2 * radius + deltaRadius,
        220,
        320,
        willyConfig.priColor,
        willyConfig.bgColor
    );
    tft.drawArc(
        iconCenterX,
        iconCenterY - radius,
        2.5 * radius + 2 * deltaRadius,
        2 * radius + 2 * deltaRadius,
        220,
        320,
        willyConfig.priColor,
        willyConfig.bgColor
    );
}
