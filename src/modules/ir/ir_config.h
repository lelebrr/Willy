/**
 * @file ir_config.h
 * @brief Configuracao do infravermelho: modulo ligado a placa, ajustes de envio e de leitura.
 *
 * Os ajustes avancados so valem com mode == IR_MODE_ADVANCED. Quem os aplica e o ir_utils.
 */
#ifndef __IR_CONFIG_H__
#define __IR_CONFIG_H__

#include <Arduino.h>

enum IRMode : uint8_t {
    IR_MODE_STANDARD = 0, // cada protocolo usa a propria frequencia e o proprio duty
    IR_MODE_ADVANCED = 1,
};

// Value in kHz, or how to get it
enum IRModulationFrequency : uint8_t {
    IR_FREQ_CUSTOM = 0,
    IR_FREQ_AUTO = 1, // a do protocolo
    IR_FREQ_36KHZ = 36,
    IR_FREQ_38KHZ = 38,
    IR_FREQ_40KHZ = 40,
};

// Value in percent, or how to get it
enum IRDutyCycle : uint8_t {
    IR_DUTY_CUSTOM = 0,
    IR_DUTY_AUTO = 1, // o do protocolo
    IR_DUTY_33_PERCENT = 33,
    IR_DUTY_50_PERCENT = 50,
};

// Pulses sent before the signal, to wake up the gain control of the receiver
enum IRPreambleMode : uint8_t {
    IR_PREAMBLE_STANDARD = 0, // nenhum
    IR_PREAMBLE_LONG = 1,     // 1 pulso
    IR_PREAMBLE_EXTRA_LONG = 2, // 3 pulsos
};

enum IRNoiseFilterMode : uint8_t {
    IR_FILTER_OFF = 0,
    IR_FILTER_LIGHT = 1,
    IR_FILTER_MEDIUM = 2,
    IR_FILTER_AGGRESSIVE = 3,
};

enum IRPowerMode : uint8_t {
    IR_POWER_NORMAL = 0, // pino com corrente padrao
    IR_POWER_HIGH = 1,   // pino com corrente maxima
    IR_POWER_BOOST = 2,  // corrente maxima e duty de 50%
};

enum IRModule : uint8_t {
    IR_MODULE_AUTO = 0, // pergunta ao YS-IRTM se ele esta ligado
    IR_MODULE_LED = 1,  // LED IR no pino TX e receptor (VS1838B, TSOP) no pino RX
    IR_MODULE_YS = 2,   // YS-IRTM por serial: so NEC
};

// Plain data: saved as it is in the internal memory. Change IR_CONFIG_KEY if the layout changes
struct IRConfig {
    IRMode mode = IR_MODE_STANDARD;
    IRModulationFrequency frequency = IR_FREQ_AUTO;
    IRDutyCycle dutyCycle = IR_DUTY_AUTO;
    IRPreambleMode preambleMode = IR_PREAMBLE_STANDARD;
    IRNoiseFilterMode noiseFilter = IR_FILTER_OFF;
    IRPowerMode powerMode = IR_POWER_NORMAL;
    IRModule module = IR_MODULE_AUTO;
    uint8_t customDutyCycle = 33;
    uint16_t customFrequencyHz = 38000; // 30000 a 60000

    bool advanced() const { return mode == IR_MODE_ADVANCED; }
    void save() const;
};

// Loads the saved configuration on the first use
IRConfig &irConfiguration();

#endif // __IR_CONFIG_H__
