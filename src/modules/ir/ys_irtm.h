/**
 * @file ys_irtm.h
 * @brief Modulo infravermelho YS-IRTM (UART 9600). So fala NEC de 32 bits.
 *
 * Protocolo: https://github.com/mcauser/micropython-ys-irtm
 */
#ifndef __YS_IRTM_H__
#define __YS_IRTM_H__

#include <Arduino.h>
#include <HardwareSerial.h>

class YS_IRTM {
public:
  void begin(); // nos pinos IR TX/RX configurados
  void end();
  // Pergunta ao modulo se ele esta la, sem emitir nada
  bool detect();
  // Bytes na ordem em que vao ao ar; o modulo acrescenta o complemento do comando
  bool send(uint8_t addr0, uint8_t addr1, uint8_t command);
  bool receive(uint8_t bytes[3]);

private:
  bool request(uint8_t command, uint8_t d1, uint8_t d2, uint8_t d3);
  HardwareSerial _serial = HardwareSerial(1);
  bool _running = false;
};

extern YS_IRTM ysIrtm;

#endif
