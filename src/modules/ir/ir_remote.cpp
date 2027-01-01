#include "ir_remote.h"
#include "TV-B-Gone.h" // for checkIrTxPin()
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"
#include "core/utils.h"
#include "custom_ir.h"
#include "ir_utils.h"
#include <IRac.h>
#include <Preferences.h>
#include <set>

///////////////////////////////////////////////////////////////////////////////////////////////////
// TV

static const char *const IR_TV_BUTTONS[] = {"Ligar/Desligar", "Volume +", "Volume -", "Mudo",
                                            "Canal +",        "Canal -",  "Entrada"};

const IRTvBrand IR_TV_BRANDS[] = {
    {"Samsung",    "Samsung32", 0x07,     {0x02, 0x07, 0x0B, 0x0F, 0x12, 0x10, 0x01},          256},
    {"LG",         "NEC",       0x04,     {0x08, 0x02, 0x03, 0x09, 0x00, 0x01, 0x0B},          256},
    {"Sony",       "SIRC",      0x01,     {0x15, 0x12, 0x13, 0x14, 0x10, 0x11, 0x25},          128},
    {"Panasonic",  "Kaseikyo",  0x200280, {0x3D0, 0x200, 0x210, 0x320, 0x340, 0x350, 0x050},   256},
    {"Philips",    "RC6",       0x00,     {0x0C, 0x10, 0x11, 0x0D, 0x20, 0x21, 0x38},          256},
    {"Toshiba",    "NEC",       0x40,     {0x12, 0x1A, 0x1E, 0x10, 0x1B, 0x1F, 0x0F},          256},
};
const size_t IR_TV_BRAND_COUNT = sizeof(IR_TV_BRANDS) / sizeof(IR_TV_BRANDS[0]);

// In the Kaseikyo of Panasonic the 4 low bits are not part of the key
uint16_t IRTvBrand::command(uint16_t n) const { return strcmp(protocol, "Kaseikyo") == 0 ? n << 4 : n; }

const IRTvBrand *chooseTvBrand() {
    const IRTvBrand *brand = nullptr;
    options.clear();
    for (size_t i = 0; i < IR_TV_BRAND_COUNT; i++) {
        const IRTvBrand *b = &IR_TV_BRANDS[i];
        options.push_back({b->name, [&brand, b]() { brand = b; }});
    }
    addOptionToMainMenu();
    loopOptions(options, MENU_TYPE_SUBMENU, "Marca da TV");
    return brand;
}

static void showNotSent() {
    displayError(irUsesYsModule() ? "O YS-IRTM so envia NEC" : "Sinal nao enviado");
    delay(1000);
}

void irTvRemote() {
    checkIrTxPin();
    const IRTvBrand *brand = chooseTvBrand();
    if (!brand) return;

    int button = -1;
    std::vector<Option> buttons;
    for (int i = 0; i <= IR_TV_INPUT; i++) {
        buttons.push_back({IR_TV_BUTTONS[i], [&button, i]() { button = i; }});
    }
    buttons.push_back({"Voltar", yield});

    int idx = 0;
    while (true) {
        button = -1;
        idx = loopOptions(buttons, MENU_TYPE_SUBMENU, brand->name, idx);
        if (button < 0) break;
        IRFrame frame;
        brand->frame(brand->commands[button], frame);
        if (!irSendFrame(frame, willyConfigPins.irTxRepeats)) showNotSent();
    }
    returnToMenu = true;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// Air conditioner

struct NamedValue {
    const char *name;
    int value;
};

static const NamedValue AC_MODES[] = {
    {"Frio",      (int)stdAc::opmode_t::kCool},
    {"Quente",    (int)stdAc::opmode_t::kHeat},
    {"Desumidif", (int)stdAc::opmode_t::kDry },
    {"Ventilar",  (int)stdAc::opmode_t::kFan },
    {"Auto",      (int)stdAc::opmode_t::kAuto},
};
static const NamedValue AC_FANS[] = {
    {"Auto",   (int)stdAc::fanspeed_t::kAuto  },
    {"Minimo", (int)stdAc::fanspeed_t::kMin   },
    {"Baixo",  (int)stdAc::fanspeed_t::kLow   },
    {"Medio",  (int)stdAc::fanspeed_t::kMedium},
    {"Alto",   (int)stdAc::fanspeed_t::kHigh  },
    {"Maximo", (int)stdAc::fanspeed_t::kMax   },
};

template <size_t N> static String nameOf(const NamedValue (&list)[N], int value) {
    for (const NamedValue &v : list)
        if (v.value == value) return v.name;
    return "?";
}

template <size_t N> static int nextOf(const NamedValue (&list)[N], int value) {
    for (size_t i = 0; i < N; i++)
        if (list[i].value == value) return list[(i + 1) % N].value;
    return list[0].value;
}

// Plain data, saved as it is
struct SavedAc {
    int16_t protocol, model, degrees, mode, fan;
    bool swing, power;
};

static void saveAc(const stdAc::state_t &ac) {
    SavedAc s = {
        (int16_t)ac.protocol, ac.model, (int16_t)ac.degrees, (int16_t)ac.mode, (int16_t)ac.fanspeed,
        ac.swingv != stdAc::swingv_t::kOff, ac.power
    };
    Preferences prefs;
    if (!prefs.begin("willy_ir", false)) return;
    prefs.putBytes("ac1", &s, sizeof(s));
    prefs.end();
}

static bool loadAc(stdAc::state_t &ac) {
    SavedAc s;
    Preferences prefs;
    if (!prefs.begin("willy_ir", true)) return false;
    bool ok = prefs.getBytes("ac1", &s, sizeof(s)) == sizeof(s);
    prefs.end();
    if (!ok || !IRac::isProtocolSupported((decode_type_t)s.protocol)) return false;
    ac.protocol = (decode_type_t)s.protocol;
    ac.model = s.model;
    ac.degrees = s.degrees;
    ac.mode = (stdAc::opmode_t)s.mode;
    ac.fanspeed = (stdAc::fanspeed_t)s.fan;
    ac.power = s.power;
    ac.swingv = s.swing ? stdAc::swingv_t::kAuto : stdAc::swingv_t::kOff;
    return true;
}

// Learns protocol, model and settings from one key press of the original remote
static bool detectAc(stdAc::state_t &ac) {
    drawMainBorderWithTitle("Detectar ar");
    padprintln("");
    padprintln("Aponte o controle do ar");
    padprintln("e aperte uma tecla dele");
    padprintln("");
    padprintln("ESC para sair");

    WillyIRrecv rx;
    rx.begin();
    decode_results r;
    while (!check(EscPress)) {
        if (rx.decode(&r)) {
            stdAc::state_t found;
            IRac::initState(&found);
            if (IRac::isProtocolSupported(r.decode_type) && IRAcUtils::decodeToState(&r, &found)) {
                ac = found;
                if (ac.mode == stdAc::opmode_t::kOff) ac.mode = stdAc::opmode_t::kCool;
                displaySuccess(typeToString(ac.protocol), true);
                return true;
            }
            displayWarning(
                r.decode_type == UNKNOWN ? String("Protocolo desconhecido. Use Ler IR (RAW)")
                                         : typeToString(r.decode_type) + " nao e ar suportado",
                true
            );
            return false;
        }
        delay(10);
    }
    return false;
}

static void chooseAcProtocol(stdAc::state_t &ac) {
    std::vector<Option> brands;
    for (int i = 1; i <= kLastDecodeType; i++) {
        decode_type_t type = (decode_type_t)i;
        if (!IRac::isProtocolSupported(type)) continue;
        brands.push_back({typeToString(type).c_str(), [&ac, type]() {
                              ac.protocol = type;
                              ac.model = -1;
                          }});
    }
    loopOptions(brands, MENU_TYPE_SUBMENU, "Protocolo do ar");
}

void irAcRemote() {
    if (!irNeedsLed()) return;
    checkIrTxPin();

    stdAc::state_t ac;
    IRac::initState(&ac);
    ac.protocol = UNKNOWN;
    ac.mode = stdAc::opmode_t::kCool;
    ac.degrees = 23;
    ac.celsius = true;
    ac.power = false;
    loadAc(ac);
    // Some remotes only send "change power": the library needs the last state to know what to send
    stdAc::state_t lastSent = ac;

    int idx = 0;
    bool leave = false, send = false;
    while (!leave) {
        bool known = ac.protocol != UNKNOWN;
        send = false;
        bool power = ac.power;
        bool swing = ac.swingv != stdAc::swingv_t::kOff;
        std::vector<Option> items = {
            {"Detectar pelo controle", [&]() {
                 if (detectAc(ac)) lastSent = ac;
             }},
            {"Marca: " + (known ? typeToString(ac.protocol) : String("escolher")),
             [&]() { chooseAcProtocol(ac); }},
        };
        if (known) {
            items.insert(
                items.begin(),
                {
                    {"Ligar / enviar ajustes", [&]() { power = send = true; }},
                    {"Desligar", [&]() {
                         power = false;
                         send = true;
                     }},
                    {"Temperatura +  (" + String((int)ac.degrees) + "C)",
                     [&]() { ac.degrees = min(ac.degrees + 1, 32.0f); }},
                    {"Temperatura -  (" + String((int)ac.degrees) + "C)",
                     [&]() { ac.degrees = max(ac.degrees - 1, 16.0f); }},
                    {"Modo: " + nameOf(AC_MODES, (int)ac.mode),
                     [&]() { ac.mode = (stdAc::opmode_t)nextOf(AC_MODES, (int)ac.mode); }},
                    {"Vento: " + nameOf(AC_FANS, (int)ac.fanspeed),
                     [&]() { ac.fanspeed = (stdAc::fanspeed_t)nextOf(AC_FANS, (int)ac.fanspeed); }},
                    {String("Oscilar: ") + (swing ? "sim" : "nao"),
                     [&]() { ac.swingv = swing ? stdAc::swingv_t::kOff : stdAc::swingv_t::kAuto; }},
                }
            );
        }
        items.push_back({"Voltar", [&]() { leave = true; }});

        idx = loopOptions(items, MENU_TYPE_SUBMENU, "Controle de ar", idx);
        if (idx < 0) break;
        if (!send) continue;

        displayTextLine("Enviando..");
        ac.power = power;
        setup_ir_pin(willyConfigPins.irTx, OUTPUT);
        {
            IRac remote(willyConfigPins.irTx);
            if (!remote.sendAc(ac, &lastSent)) showNotSent();
        }
        digitalWrite(willyConfigPins.irTx, LED_OFF);
        lastSent = ac;
        saveAc(ac);
    }
    returnToMenu = true;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// Universal: the same button of every .ir file on the card

struct ButtonNames {
    const char *title;
    const char *names; // accepted in the files: lower case, without separators
};

static const ButtonNames UNIVERSAL_BUTTONS[] = {
    {"Ligar/Desligar", "|power|pwr|poweronoff|onoff|powertoggle|standby|"             },
    {"Desligar",       "|poweroff|off|"                                              },
    {"Volume +",       "|volup|volumeup|vol+|volume+|volu|"                          },
    {"Volume -",       "|voldn|voldown|volumedown|vol-|volume-|vold|"                },
    {"Mudo",           "|mute|mudo|volmute|"                                         },
    {"Canal +",        "|chnext|chup|channelup|ch+|cha+|channel+|channup|chnup|"     },
    {"Canal -",        "|chprev|chdown|channeldown|ch-|cha-|channel-|chandn|channdown|chndown|chdn|"},
};

static bool isButton(const String &name, const ButtonNames &button) {
    String key = "|";
    for (size_t i = 0; i < name.length(); i++) {
        char c = tolower(name[i]);
        if (isalnum(c) || c == '+' || c == '-') key += c;
    }
    key += "|";
    return strstr(button.names, key.c_str()) != nullptr;
}

void irUniversalRemote() {
    FS *fs = nullptr;
    checkIrTxPin();
    if (!irStorage(fs)) {
        displayError("Sem armazenamento disponivel", true);
        return;
    }

    String folder;
    options.clear();
    for (const char *path : {"/infrared/TVs", "/infrared/ACs", "/infrared", "/WillyIR"}) {
        if (fs->exists(path)) options.push_back({path, [&folder, path]() { folder = path; }});
    }
    if (options.empty()) {
        displayError("Copie a pasta infrared para o cartao SD", true);
        return;
    }
    addOptionToMainMenu();
    loopOptions(options, MENU_TYPE_SUBMENU, "Arquivos .ir de");
    if (folder == "") return;

    const ButtonNames *button = nullptr;
    options.clear();
    for (const ButtonNames &b : UNIVERSAL_BUTTONS) options.push_back({b.title, [&button, &b]() { button = &b; }});
    addOptionToMainMenu();
    loopOptions(options, MENU_TYPE_SUBMENU, "Botao");
    if (!button) return;

    drawMainBorderWithTitle("Universal: " + String(button->title));
    padprintln("");
    padprintln("Procurando arquivos...");
    std::vector<String> files;
    irListFiles(fs, folder, files);
    padprintln(String(files.size()) + " arquivos");
    padprintln("");
    padprintln("OK quando o aparelho responder");
    padprintln("ESC para sair");

    std::set<uint32_t> sent; // many files repeat the same code
    std::vector<IRCode> last;
    bool found = false, stop = false;
    size_t done = 0;
    check(SelPress);
    for (const String &path : files) {
        done++;
        forEachIrCode(fs, path, [&](const IRCode &code) {
            stop = check(EscPress);
            found = check(SelPress);
            if (stop || found) return false;
            if (!isButton(code.name, *button)) return true;
            String key = code.protocol + code.address + code.command + code.data;
            uint32_t hash = 2166136261u; // FNV-1a
            for (size_t i = 0; i < key.length(); i++) hash = (hash ^ (uint8_t)key[i]) * 16777619u;
            if (!sent.insert(hash).second) return true;

            tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
            tft.setCursor(10, tftHeight - 40);
            tft.printf("Arquivo %u de %u, %u codigos   ", done, files.size(), sent.size());
            if (!sendIRCommand(&code, true)) return true;
            last.push_back(code);
            last.back().filepath = path;
            // the person reacts late: the right code may be one of the previous ones
            if (last.size() > 4) last.erase(last.begin());
            delay(150);
            return true;
        });
        if (stop || found) break;
        found = check(SelPress);
        if (found) break;
    }

    returnToMenu = true;
    if (stop) return;
    if (!found || last.empty()) {
        displayWarning(sent.empty() ? "Nenhum arquivo tem esse botao" : "Fim da lista", true);
        return;
    }

    // Repeat the last ones, one by one, to know which it was
    int idx = last.size() - 1;
    while (true) {
        const IRCode *chosen = nullptr;
        std::vector<Option> tries;
        for (const IRCode &c : last) {
            String file = c.filepath.substring(c.filepath.lastIndexOf('/') + 1);
            tries.push_back({file.c_str(), [&chosen, &c]() { chosen = &c; }});
        }
        tries.push_back({"Sair", yield});
        idx = loopOptions(tries, MENU_TYPE_SUBMENU, "Testar de novo", idx);
        if (!chosen) return;

        sendIRCommand(chosen);
        bool save = false;
        options = {
            {"Nao foi esse", yield},
            {"Foi esse: salvar", [&]() { save = true; }},
        };
        loopOptions(options);
        if (save) {
            IRCode code = *chosen;
            String file = code.filepath.substring(code.filepath.lastIndexOf('/') + 1);
            code.name += " " + file.substring(0, file.length() - 3);
            if (irAppendSignal(fs, "encontrados", code)) displaySuccess("Salvo em WillyIR/encontrados.ir", true);
            else displayError("Erro ao gravar", true);
            return;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// Repeater

void irRepeater() {
    checkIrTxPin();
    drawMainBorderWithTitle("Repetidor IR");
    padprintln("");
    padprintln("Repete todo sinal que receber");
    padprintln("");
    padprintln("ESC para sair");

    WillyIRrecv rx;
    decode_results r;
    uint32_t count = 0;
    rx.begin();
    while (!check(EscPress)) {
        if (!rx.decode(&r)) {
            delay(5);
            continue;
        }
        if (r.overflow) {
            rx.resume();
            continue;
        }
        IRCode code = irCodeFromResult(r);
        rx.end(); // does not listen to what it sends itself
        bool ok = sendIRCommand(&code, true);
        tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
        tft.setCursor(10, tftHeight - 40);
        tft.printf(
            "%lu: %s %s        ", (unsigned long)++count, code.type == "raw" ? "RAW" : code.protocol.c_str(),
            ok ? "repetido" : "NAO enviado"
        );
        delay(100);
        rx.begin();
    }
    returnToMenu = true;
}
