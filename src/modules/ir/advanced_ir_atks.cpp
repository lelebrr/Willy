/**
 * @file advanced_ir_atks.cpp
 * @brief Ferramentas de infravermelho avancadas: tudo aqui envia ou mede sinais reais.
 *
 * AVISO: Este código é fornecido exclusivamente para fins educacionais e de pesquisa.
 * O uso indevido pode ser ilegal. Use apenas em ambientes controlados e com autorização.
 */

#include "advanced_ir_atks.h"
#include "TV-B-Gone.h" // for checkIrTxPin()
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/settings.h"
#include "core/utils.h"
#include "custom_ir.h"
#include "globals.h"
#include "ir_remote.h"
#include "ir_utils.h"
#include <WebServer.h>
#include <WiFi.h>

void advancedIRAtksMenu() {
    options = {
        {"IR Fuzzer",         irProtocolFuzzer          },
        {"Pattern Learner",   autoPatternMatcherLearner },
        {"Anti-Replay",       irAntiReplayVariableTiming},
        {"WiFi Remote",       irWifiRemoteBridge        },
        {"Repetir Comando",   stealthLowDutyIRBlaster   },
        {"Identificar Marca", smartIRDevicePredictor    },
        {"Testar Marca",      offlineIRDatabaseBrute    },
        {"Varias TVs",        synchronizedMultiIRAttack },
        {"Waveform View",     irWaveformVisualizer      }
    };
    addOptionToMainMenu();
    loopOptions(options, MENU_TYPE_SUBMENU, "Ataques IR Avancados");
}

// Title and lines of a tool screen, the last one being how to leave
static void toolScreen(const char *title, std::initializer_list<String> lines) {
    drawMainBorderWithTitle(title);
    tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
    padprintln("");
    for (const String &line : lines) padprintln(line);
    padprintln("");
    padprintln("ESC para sair");
}

// Line at the bottom that changes while the tool runs
static void toolStatus(const String &text) {
    tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
    tft.setCursor(10, tftHeight - 30);
    tft.print(text + "      ");
}

// False: left with ESC
static bool waitSignal(WillyIRrecv &rx, decode_results &r) {
    while (!check(EscPress)) {
        if (rx.decode(&r)) {
            if (!r.overflow) return true;
            toolStatus("Sinal longo demais");
            rx.resume();
        }
        delay(10);
    }
    return false;
}

//================================================================================
// 1. IR PROTOCOL FUZZER
//================================================================================

void irProtocolFuzzer() {
    static const std::vector<const char *> ALL = {"NEC", "Samsung32", "SIRC", "RC5", "RC6"};
    std::vector<const char *> protocols;
    uint16_t perProtocol = 100, pause = 50;

    options = {
        {"Todos Protocolos", [&]() { protocols = ALL; }                         },
        {"NEC Foco",         [&]() { protocols = {"NEC"}; }                     },
        {"Samsung Foco",     [&]() { protocols = {"Samsung32"}; }               },
        {"Agressivo",        [&]() { protocols = ALL, perProtocol = 1000, pause = 10; }},
    };
    addOptionToMainMenu();
    loopOptions(options);
    if (protocols.empty()) return;
    checkIrTxPin();

    toolScreen(
        "IR Fuzzer",
        {"Codigos validos ao acaso", String(perProtocol) + " por protocolo", "",
         "OK salva os 5 ultimos no cartao"}
    );

    std::vector<IRCode> last;
    uint32_t sent = 0;
    bool stop = false;
    while (!stop) {
        uint32_t before = sent;
        for (const char *protocol : protocols) {
            for (int i = 0; i < perProtocol && !stop; i++) {
                // The encoder cuts address and command to the size of each protocol
                IRCode code(protocol, irFieldText(random(256)), irFieldText(random(256)));
                IRFrame frame;
                irEncodeFlipper(
                    protocol, irFieldValue(code.address.c_str()), irFieldValue(code.command.c_str()), frame
                );
                if (!irSendFrame(frame)) break; // the YS-IRTM only sends NEC
                sent++;
                code.type = "parsed";
                code.name = String(protocol) + " " + String(sent);
                last.push_back(code);
                if (last.size() > 5) last.erase(last.begin());
                if (sent % 5 == 1) {
                    toolStatus(
                        String(sent) + ": " + protocol + " " + code.address.substring(0, 2) + " " +
                        code.command.substring(0, 2)
                    );
                }

                if (check(SelPress)) {
                    FS *fs = nullptr;
                    bool ok = irStorage(fs);
                    for (const IRCode &c : last) ok = ok && irAppendSignal(fs, "fuzzer", c);
                    toolStatus(ok ? "Salvo em WillyIR/fuzzer.ir" : "Erro ao salvar");
                    delay(1000);
                }
                delay(pause);
                stop = check(EscPress);
            }
            if (stop) break;
        }
        if (sent == before && !stop) {
            displayError("O YS-IRTM so envia NEC", true);
            break;
        }
    }
    returnToMenu = true;
}

//================================================================================
// 2. AUTO PATTERN MATCHER LEARNER
//================================================================================

void autoPatternMatcherLearner() {
    if (!irNeedsLed()) return;
    toolScreen("Pattern Learner", {"Aponte o controle e aperte uma tecla"});

    WillyIRrecv rx;
    decode_results r;
    IRCode code;
    int learned = 0;
    rx.begin();
    while (!check(EscPress)) {
        if (rx.decode(&r)) {
            IRTimingAnalysis a;
            std::vector<uint16_t> timings = irTimings(r);
            if (r.overflow || !irAnalyze(timings, a)) {
                toolStatus("Sinal curto ou longo demais");
                rx.resume();
                continue;
            }
            code = irCodeFromResult(r, true); // raw: works with any remote
            toolScreen(
                "Pattern Learner",
                {"Protocolo: " + typeToString(r.decode_type),
                 a.headerMark ? "Inicio: " + String(a.headerMark) + " / " + String(a.headerSpace) + " us"
                              : String("Inicio: nenhum"),
                 "Pulso: " + String(a.bitMark) + " us",
                 a.oneSpace > a.zeroSpace
                     ? "Pausas: " + String(a.zeroSpace) + " e " + String(a.oneSpace) + " us"
                     : "Pausa: " + String(a.zeroSpace) + " us",
                 String("Dados: ") + (a.spaceCoded ? "no tamanho da pausa" : "no pulso ou na fase"),
                 String(a.pulses) + " pulsos", "OK para salvar"}
            );
            check(SelPress);
            rx.resume();
        }

        if (check(SelPress) && code.data.length()) {
            code.name = keyboard("Tecla" + String(learned), 30, "Nome da tecla:");
            FS *fs = nullptr;
            if (code.name != "\x1B" && code.name != "") {
                if (irStorage(fs) && irAppendSignal(fs, "aprendidos", code)) {
                    learned++;
                    displaySuccess("Salvo em WillyIR/aprendidos.ir", true);
                } else displayError("Erro ao salvar", true);
            }
            code = IRCode();
            toolScreen("Pattern Learner", {"Aponte o controle e aperte uma tecla"});
        }
        delay(10);
    }
    returnToMenu = true;
}

//================================================================================
// 3. IR ANTI-REPLAY VARIABLE TIMING
//================================================================================

// Real remotes never repeat the same timings. It does not get around rolling codes
static std::vector<uint16_t> applyJitter(std::vector<uint16_t> timings, uint8_t percent) {
    for (uint16_t &us : timings) {
        int32_t variation = us * percent / 100;
        us = constrain(us + random(-variation, variation + 1), 1, UINT16_MAX);
    }
    return timings;
}

void irAntiReplayVariableTiming() {
    if (!irNeedsLed()) return;
    checkIrTxPin();
    toolScreen("Anti-Replay", {"Capturando o sinal base...", "Aponte o controle remoto"});

    std::vector<uint16_t> base;
    String protocol;
    {
        WillyIRrecv rx;
        decode_results r;
        rx.begin();
        if (!waitSignal(rx, r)) {
            returnToMenu = true;
            return;
        }
        base = irTimings(r);
        protocol = typeToString(r.decode_type);
    }

    int low = 0, high = 0;
    options = {
        {"Jitter 5-15%",  [&]() { low = 5, high = 15; } },
        {"Jitter 10-20%", [&]() { low = 10, high = 20; }},
        {"Jitter 20-30%", [&]() { low = 20, high = 30; }},
    };
    addOptionToMainMenu();
    loopOptions(options);
    if (!high) return;

    toolScreen(
        "Anti-Replay", {"Enviando com tempos variados", "", "Protocolo: " + protocol,
                        "Jitter: " + String(low) + "-" + String(high) + "%"}
    );
    for (uint32_t count = 1; !check(EscPress); count++) {
        uint8_t percent = random(low, high + 1);
        irSendRaw(applyJitter(base, percent), 38000);
        toolStatus("Enviados: " + String(count) + " (" + String(percent) + "%)");
        delay(100);
    }
    returnToMenu = true;
}

//================================================================================
// 5. IR WIFI REMOTE BRIDGE
//================================================================================

static FS *bridgeFs = nullptr;

static String htmlEscape(String text) {
    text.replace("&", "&amp;");
    text.replace("<", "&lt;");
    text.replace(">", "&gt;");
    text.replace("\"", "&quot;");
    text.replace("'", "&#39;");
    return text;
}

// The characters that would end or change a value of the query. The browser encodes the others
static String queryEscape(String text) {
    text.replace("%", "%25");
    text.replace("&", "%26");
    text.replace("#", "%23");
    text.replace("+", "%2B");
    text.replace("'", "%27");
    text.replace(" ", "%20");
    return htmlEscape(text);
}

static bool isIrPath(const String &path) {
    return (path.startsWith("/WillyIR/") || path.startsWith("/infrared/")) && path.indexOf("..") < 0 &&
           path.endsWith(".ir");
}

static const char BRIDGE_HEAD[] =
    "<!DOCTYPE html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width'>"
    "<title>Willy IR</title><style>body{font-family:sans-serif;background:#111;color:#eee;margin:16px}"
    "a{color:#6cf;display:block;padding:10px 0}button{padding:14px;margin:4px;border:0;border-radius:8px;"
    "background:#a33;color:#fff;font-size:16px}input,select{padding:10px;margin:4px;font-size:16px}"
    "</style></head><body><h2>Willy IR</h2><p id='s'></p><script>async function s(b){"
    "let r=await fetch('/send',{method:'POST',body:new URLSearchParams(b)});"
    "document.getElementById('s').textContent=await r.text()}</script>";

static void bridgeHome(WebServer &web) {
    web.setContentLength(CONTENT_LENGTH_UNKNOWN);
    web.send(200, "text/html", BRIDGE_HEAD);
    web.sendContent(
        "<form onsubmit=\"s({protocol:p.value,code:c.value});return false\"><select id='p'><option>NEC"
        "<option>SAMSUNG<option>SONY<option>LG<option>PANASONIC</select><input id='c' "
        "placeholder='0x20DF10EF' required><button>Enviar</button></form>"
    );
    std::vector<String> files;
    if (bridgeFs) {
        irListFiles(bridgeFs, "/WillyIR", files);
        irListFiles(bridgeFs, "/infrared", files);
    }
    if (files.empty()) web.sendContent("<p>Nenhum arquivo .ir no cartao.</p>");
    for (const String &file : files) {
        web.sendContent("<a href='/file?f=" + queryEscape(file) + "'>" + htmlEscape(file) + "</a>");
    }
    web.sendContent("</body></html>");
    web.sendContent("");
}

static void bridgeFile(WebServer &web) {
    String path = web.arg("f");
    if (!bridgeFs || !isIrPath(path) || !bridgeFs->exists(path)) {
        web.send(404, "text/plain", "Arquivo nao encontrado");
        return;
    }
    web.setContentLength(CONTENT_LENGTH_UNKNOWN);
    web.send(200, "text/html", BRIDGE_HEAD);
    web.sendContent("<a href='/'>Voltar</a><h3>" + htmlEscape(path) + "</h3>");
    int index = 0;
    forEachIrCode(bridgeFs, path, [&](const IRCode &code) {
        String file = htmlEscape(path);
        web.sendContent(
            "<button data-f=\"" + file + "\" onclick='s({f:this.dataset.f,i:" + String(index) + "})'>" +
            htmlEscape(code.name != "" ? code.name : "Sinal " + String(index + 1)) + "</button>"
        );
        index++;
        return true;
    });
    web.sendContent("</body></html>");
    web.sendContent("");
}

static void bridgeSend(WebServer &web) {
    bool ok = false;
    if (web.hasArg("f")) {
        String path = web.arg("f");
        int wanted = web.arg("i").toInt(), index = 0;
        if (bridgeFs && isIrPath(path)) {
            forEachIrCode(bridgeFs, path, [&](const IRCode &code) {
                if (index++ != wanted) return true;
                ok = sendIRCommand(&code, true);
                return false;
            });
        }
    } else if (web.arg("code").length()) {
        String protocol = web.arg("protocol");
        decode_type_t type = strToDecodeType(protocol.c_str());
        if (type != UNKNOWN && !hasACState(type)) {
            ok = sendDecodedCommand(protocol, web.arg("code"), IRsend::defaultBits(type), true);
        }
    }
    web.send(ok ? 200 : 400, "text/plain", ok ? "Enviado" : "Nao enviado");
}

void irWifiRemoteBridge() {
    returnToMenu = true;
    if (WiFi.status() != WL_CONNECTED) {
        displayError("Conecte ao WiFi primeiro", true);
        return;
    }
    if (isWebUIActive) {
        displayError("Pare a WebUI primeiro: ela usa a mesma porta", true);
        return;
    }
    checkIrTxPin();
    bridgeFs = nullptr;
    irStorage(bridgeFs);

    WebServer web(80);
    auto guarded = [&web](void (*page)(WebServer &)) {
        return [&web, page]() {
            if (!web.authenticate(willyConfig.webUI.user.c_str(), willyConfig.webUI.pwd.c_str())) {
                web.requestAuthentication();
                return;
            }
            page(web);
        };
    };
    web.on("/", HTTP_GET, guarded(bridgeHome));
    web.on("/file", HTTP_GET, guarded(bridgeFile));
    web.on("/send", HTTP_POST, guarded(bridgeSend));
    web.begin();

    toolScreen(
        "WiFi IR Remote", {"Abra no celular:", "http://" + WiFi.localIP().toString(), "",
                           "Usuario e senha: os da WebUI"}
    );
    while (!check(EscPress)) {
        web.handleClient();
        delay(5);
    }
    web.stop();
    returnToMenu = true;
}

//================================================================================
// 6. REPETIR COMANDO
//================================================================================

void stealthLowDutyIRBlaster() {
    uint32_t code = 0;
    options = {
        {"Power TV LG",  [&]() { code = 0x20DF10EF; }},
        {"Volume + LG",  [&]() { code = 0x20DF40BF; }},
        {"Canal + LG",   [&]() { code = 0x20DF00FF; }},
        {"NEC Digitado", [&]() {
             String typed = hex_keyboard("", 8, "Codigo NEC (32 bits):");
             if (typed != "\x1B") code = strtoul(typed.c_str(), nullptr, 16);
         }},
    };
    addOptionToMainMenu();
    loopOptions(options, MENU_TYPE_SUBMENU, "Repetir Comando");
    if (code == 0) return;
    checkIrTxPin();

    toolScreen("Repetir Comando", {"NEC 0x" + String(code, HEX) + " a cada 0,5 s"});
    IRFrame frame;
    frame.type = NEC;
    frame.data = code;
    frame.bits = 32;
    for (uint32_t count = 1; !check(EscPress); count++) {
        if (!irSendFrame(frame)) {
            displayError("O modulo nao enviou", true);
            break;
        }
        toolStatus("Enviados: " + String(count));
        delay(500);
    }
    returnToMenu = true;
}

//================================================================================
// 7. SMART IR DEVICE PREDICTOR
//================================================================================

// Only what the signal itself tells: some protocols belong to one brand, NEC is shared
static String brandFromSignal(const decode_results &r, const IRCode &code) {
    for (size_t i = 0; i < IR_TV_BRAND_COUNT; i++) {
        const IRTvBrand &b = IR_TV_BRANDS[i];
        if (code.protocol == b.protocol && irFieldValue(code.address.c_str()) == b.address)
            return String("TV ") + b.name;
    }
    if (hasACState(r.decode_type)) return "ar " + typeToString(r.decode_type);
    switch (r.decode_type) {
        case decode_type_t::NEC: return "varias usam NEC";
        case decode_type_t::RC5:
        case decode_type_t::RC6: return "Philips ou compativel";
        case decode_type_t::UNKNOWN: return "desconhecida";
        default: return typeToString(r.decode_type);
    }
}

void smartIRDevicePredictor() {
    toolScreen("Identificar Marca", {"Aponte o controle e aperte uma tecla"});
    WillyIRrecv rx;
    decode_results r;
    rx.begin();
    while (waitSignal(rx, r)) {
        IRCode code = irCodeFromResult(r);
        bool parsed = code.type == "parsed";
        toolScreen(
            "Identificar Marca",
            {"Marca: " + brandFromSignal(r, code),
             "Protocolo: " + (parsed ? code.protocol : typeToString(r.decode_type)),
             parsed ? "Endereco: " + code.address : String(r.bits) + " bits",
             parsed ? "Comando: " + code.command : String(r.rawlen - 1) + " tempos"}
        );
        rx.resume();
    }
    returnToMenu = true;
}

//================================================================================
// 8. TESTAR MARCA
//================================================================================

void offlineIRDatabaseBrute() {
    const IRTvBrand *brand = chooseTvBrand();
    if (!brand) return;
    checkIrTxPin();

    toolScreen("Testar Marca", {"Todos os comandos de TV " + String(brand->name)});
    int n = 0;
    for (; n < brand->total && !check(EscPress); n++) {
        IRFrame frame;
        brand->frame(brand->command(n), frame);
        if (!irSendFrame(frame)) {
            displayError("O YS-IRTM so envia NEC", true);
            returnToMenu = true;
            return;
        }
        toolStatus("Comando " + String(n + 1) + " de " + String(brand->total));
        delay(100);
    }
    if (n == brand->total) displaySuccess("Todos enviados", true);
    returnToMenu = true;
}

//================================================================================
// 9. VARIAS TVS
//================================================================================

void synchronizedMultiIRAttack() {
    uint32_t chosen = 0; // one bit per brand
    bool start = false;
    int idx = 0;
    while (!start) {
        options.clear();
        for (size_t i = 0; i < IR_TV_BRAND_COUNT; i++) {
            options.push_back({String(IR_TV_BRANDS[i].name), [&chosen, i]() { chosen ^= 1u << i; },
                               (chosen >> i & 1) != 0});
        }
        options.push_back({"Enviar Power", [&]() { start = true; }});
        addOptionToMainMenu();
        idx = loopOptions(options, idx);
        if (idx == -1 || returnToMenu) return;
        if (start && !chosen) {
            displayError("Escolha ao menos uma TV", true);
            start = false;
        }
    }
    checkIrTxPin();

    toolScreen("Varias TVs", {"Enviando Power a cada 0,5 s"});
    for (uint32_t rounds = 1; !check(EscPress); rounds++) {
        int failed = 0;
        for (size_t i = 0; i < IR_TV_BRAND_COUNT; i++) {
            if (!(chosen >> i & 1)) continue;
            IRFrame frame;
            IR_TV_BRANDS[i].frame(IR_TV_BRANDS[i].commands[IR_TV_POWER], frame);
            failed += !irSendFrame(frame);
            delay(50);
        }
        toolStatus("Envios: " + String(rounds) + (failed ? ", " + String(failed) + " sem suporte" : ""));
        delay(500);
    }
    returnToMenu = true;
}

//================================================================================
// 10. IR WAVEFORM VISUALIZER
//================================================================================

static void drawIRWaveform(const std::vector<uint16_t> &timings, uint32_t total, int x, int y, int w, int h) {
    uint32_t elapsed = 0;
    for (size_t i = 0; i < timings.size(); i++) {
        // From the total time, so that the rounding of each piece does not add up
        int from = x + (uint64_t)elapsed * w / total;
        elapsed += timings[i];
        int to = x + (uint64_t)elapsed * w / total;
        bool mark = i % 2 == 0;
        tft.drawFastVLine(from, y, h, TFT_DARKGREY);
        tft.drawFastHLine(from, mark ? y : y + h, max(to - from, 1), mark ? TFT_GREEN : TFT_RED);
    }
}

void irWaveformVisualizer() {
    if (!irNeedsLed()) return;
    toolScreen("IR Waveform", {"Aponte o controle IR"});

    WillyIRrecv rx;
    decode_results r;
    rx.begin();
    while (waitSignal(rx, r)) {
        std::vector<uint16_t> timings = irTimings(r);
        uint32_t total = 0;
        for (uint16_t us : timings) total += us;
        if (total) {
            drawMainBorderWithTitle("IR Waveform");
            drawIRWaveform(timings, total, 10, 55, tftWidth - 20, 70);
            tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
            tft.setCursor(10, 145);
            tft.print("Pulsos: " + String((timings.size() + 1) / 2));
            tft.setCursor(10, 160);
            tft.print("Tempo: " + String(total / 1000.0f, 1) + " ms");
            tft.setCursor(10, 175);
            tft.print("Protocolo: " + typeToString(r.decode_type));
        }
        rx.resume();
    }
    returnToMenu = true;
}
