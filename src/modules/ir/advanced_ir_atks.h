/**
 * @file advanced_ir_atks.h
 * @brief Módulo de ataques IR avançados para fins acadêmicos e pesquisa em segurança.
 *
 * AVISO: Este código é fornecido exclusivamente para fins educacionais e de pesquisa.
 * O uso indevido pode ser ilegal. Use apenas em ambientes controlados e com autorização.
 *
 * @author Willy Team
 * @date 2026
 */

#ifndef __ADVANCED_IR_ATKS_H__
#define __ADVANCED_IR_ATKS_H__

#include <Arduino.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRrecv.h>
#include <IRutils.h>
#include <vector>

//================================================================================
// ESTRUTURAS DE DADOS
//================================================================================

/**
 * @brief Estrutura para armazenar sinais IR aprendidos
 */
struct IRLearnedSignal {
    String name;
    String protocol;
    uint64_t data;
    uint16_t bits;
    uint16_t frequency;
    std::vector<uint16_t> rawData;
    uint32_t timing_min;
    uint32_t timing_max;
    uint32_t timing_avg;
    uint8_t duty_cycle;
};

/**
 * @brief Estrutura para análise de timing
 */
struct IRTimingAnalysis {
    uint32_t header_mark;
    uint32_t header_space;
    uint32_t bit_mark;
    uint32_t one_space;
    uint32_t zero_space;
    uint32_t gap;
    bool valid;
};

//================================================================================
// 1. IR PROTOCOL FUZZER
//================================================================================
/**
 * @brief IR Protocol Fuzzer - Testa códigos aleatórios por protocolo
 *
 * O que faz: Testa códigos aleatórios por protocolo até achar crash.
 * Como faz: Loop random data em NEC/SIRC etc.
 * Para que serve: Descoberta de backdoors em TVs.
 */
void irProtocolFuzzer();

/**
 * @brief Configurações do IR Fuzzer
 */
struct IRFuzzerConfig {
    bool nec = true;
    bool sony = true;
    bool samsung = true;
    bool rc5 = true;
    bool rc6 = true;
    uint16_t codes_per_protocol = 100;
    uint16_t delay_ms = 50;
    bool random_address = true;
    bool random_command = true;
};

void irProtocolFuzzer(const IRFuzzerConfig& config);

//================================================================================
// 2. AUTO PATTERN MATCHER LEARNER
//================================================================================
/**
 * @brief Auto Pattern Matcher Learner - Aprende protocolos desconhecidos automaticamente
 *
 * O que faz: Aprende protocolos desconhecidos automaticamente.
 * Como faz: Análise de timing + salvamento no SD.
 * Para que serve: Suporte a qualquer controle novo.
 */
void autoPatternMatcherLearner();

/**
 * @brief Analisa padrão de sinal IR
 */
IRTimingAnalysis analyzeIRPattern(const std::vector<uint16_t>& rawData);

/**
 * @brief Salva sinal aprendado no SD
 */
bool saveLearnedSignal(const IRLearnedSignal& signal, const String& filename);

/**
 * @brief Carrega sinais aprendados do SD
 */
std::vector<IRLearnedSignal> loadLearnedSignals(const String& filename);

//================================================================================
// 3. IR ANTI-REPLAY VARIABLE TIMING
//================================================================================
/**
 * @brief IR Anti-Replay Variable Timing - Replay com jitter
 *
 * O que faz: Replay com jitter para burlar anti-replay.
 * Como faz: Adiciona variação de 5-15% nos tempos.
 * Para que serve: Funciona em sistemas modernos.
 */
void irAntiReplayVariableTiming();

/**
 * @brief Configurações de anti-replay
 */
struct IRAntiReplayConfig {
    uint8_t jitter_percent_min = 5;
    uint8_t jitter_percent_max = 15;
    uint8_t repeat_count = 3;
    uint32_t base_interval_ms = 100;
    bool randomize_order = false;
};

/**
 * @brief Aplica jitter a um sinal IR
 */
std::vector<uint16_t> applyJitter(const std::vector<uint16_t>& rawData, uint8_t jitterPercent);

//================================================================================
// 5. IR WIFI REMOTE BRIDGE
//================================================================================
/**
 * @brief IR WiFi Remote Bridge - Controla TV via celular
 *
 * O que faz: Controla TV via celular (web interface).
 * Como faz: WebUI do Willy + IR send.
 * Para que serve: Controle remoto em pentest físico.
 */
void irWifiRemoteBridge();

/**
 * @brief Inicia servidor web IR
 */
void startIRWebServer();

/**
 * @brief Para servidor web IR
 */
void stopIRWebServer();

// Repete o comando escolhido (LG ou codigo NEC digitado) ate ESC
void stealthLowDutyIRBlaster();
// Mostra a marca indicada pelo protocolo do sinal recebido
void smartIRDevicePredictor();
// Envia todos os comandos de TV da marca escolhida
void offlineIRDatabaseBrute();
// Envia Power para as marcas de TV marcadas
void synchronizedMultiIRAttack();

//================================================================================
// 10. IR WAVEFORM VISUALIZER
//================================================================================
/**
 * @brief IR Waveform Visualizer - Mostra forma de onda no TFT
 *
 * O que faz: Mostra forma de onda do sinal recebido no TFT.
 * Como faz: Plot LVGL em tempo real.
 * Para que serve: Análise avançada (útil + bonito no demo).
 */
void irWaveformVisualizer();

/**
 * @brief Estrutura para dados de visualização
 */
struct IRWaveformData {
    std::vector<uint16_t> rawTimings;
    std::vector<bool> states; // true = mark, false = space
    uint32_t totalTime;
    uint16_t pulseCount;
};

/**
 * @brief Desenha waveform no display
 */
void drawIRWaveform(const IRWaveformData& data, int x, int y, int width, int height);

//================================================================================
// FUNÇÕES AUXILIARES
//================================================================================

/**
 * @brief Menu principal de ataques IR avançados
 */
void advancedIRAtksMenu();

/**
 * @brief Inicializa modo de ataque IR
 */
bool initIRAttackMode();

/**
 * @brief Finaliza modo de ataque IR
 */
void deinitIRAttackMode();

/**
 * @brief Gera código IR aleatório
 */
uint64_t generateRandomIRCode();

/**
 * @brief Gera código aleatório para protocolo específico
 */
uint64_t generateRandomProtocolCode(decode_type_t protocol);

/**
 * @brief Converte protocolo para string
 */
String protocolToString(decode_type_t protocol);

/**
 * @brief Converte string para protocolo
 */
decode_type_t stringToProtocol(const String& str);

#endif // __ADVANCED_IR_ATKS_H__
