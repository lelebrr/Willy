/**
 * @file advanced_ir_atks.h
 * @brief Ferramentas de infravermelho avancadas.
 *
 * AVISO: Este código é fornecido exclusivamente para fins educacionais e de pesquisa.
 * O uso indevido pode ser ilegal. Use apenas em ambientes controlados e com autorização.
 *
 * @author Willy Team
 * @date 2026
 */

#ifndef __ADVANCED_IR_ATKS_H__
#define __ADVANCED_IR_ATKS_H__

void advancedIRAtksMenu();

// Envia quadros validos aleatorios dos protocolos escolhidos. OK guarda os ultimos em fuzzer.ir
void irProtocolFuzzer();
// Mede os tempos de um sinal qualquer e o salva em aprendidos.ir
void autoPatternMatcherLearner();
// Repete um sinal capturado variando os tempos
void irAntiReplayVariableTiming();
// Pagina web, com senha da WebUI, que envia os .ir e codigos digitados
void irWifiRemoteBridge();
// Repete o comando escolhido (LG ou codigo NEC digitado) ate ESC
void stealthLowDutyIRBlaster();
// Mostra a marca indicada pelo protocolo do sinal recebido
void smartIRDevicePredictor();
// Envia todos os comandos de TV da marca escolhida
void offlineIRDatabaseBrute();
// Envia Power para as marcas de TV marcadas
void synchronizedMultiIRAttack();
// Mostra a forma de onda do sinal recebido
void irWaveformVisualizer();

#endif // __ADVANCED_IR_ATKS_H__
