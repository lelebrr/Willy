# Shield de Joystick (Funduino / KY-023) e Infravermelho (IR)

Este capítulo detalha os componentes de entrada analógica e a infraestrutura de comunicação infravermelha (IR).

## 1. Shield de Joystick (Funduino / KY-023)

O "Joystick Shield para Arduino" (baseado no módulo KY-023) fornece controle analógico de dois eixos (X/Y) e um botão de clique (Z/SW). Este shield é amplamente utilizado em projetos Arduino e ESP32 devido à sua compatibilidade e facilidade de uso.

**Referências:**

- [Reddit: ESP32 com Funduino Joystick Shield](https://www.reddit.com/r/esp32/comments/1ck5hb7/esp32wroom32_with_funduino_joystick_shield/)
- [Arduino Forum: Funduino Joystick Shield e Nokia LCD 5110](https://forum.arduino.cc/t/funduino-joystick-shield-and-nokia-lcd-5110/311226)
- [GitHub: Joystick ESP32-S2](https://github.com/schnoog/Joystick_ESP32S2)
- [Vida de Silício: Entendendo Shield Joystick](https://portal.vidadesilicio.com.br/entendendo-shield-joystick/)

### 1.1 Especificações Técnicas

**KY-023 Joystick Module:**

- **Resolução ADC:** 12 bits (0-4095) na ESP32-S3
- **Ponto Central (Repouso):** ~2048
- **Faixa de Operação:** 0-4095
- **Tensão de Operação:** 3.3V - 5V (compatível com ESP32-S3)
- **Debounce:** Implementado no firmware
- **Consumo:** Baixo (< 5mA)

### 1.2 Pinagem Correta - ESP32-S3-WROOM-1-N8R2

| Pino do Joystick | Pino ESP32-S3 | Canal ADC | Tipo | Descrição |
| :--- | :--- | :--- | :--- | :--- |
| `VCC` | `3.3V` | - | Alimentação | Fonte de alimentação |
| `GND` | `GND` | - | Terra | Terra comum |
| `VRx` (X-axis) | `4` | `ADC1_CH3` | Analógico | Eixo X (esquerda/direita) |
| `VRy` (Y-axis) | `5` | `ADC1_CH4` | Analógico | Eixo Y (cima/baixo) |
| `SW` (Button) | `6` | - | Digital | Botão de seleção (pullup) |

### 1.3 Configuração do Firmware

**Setup Inicial:**

```cpp
// Configuração dos pinos do joystick
#define JOY_X_PIN  4    // ADC1_CH3
#define JOY_Y_PIN  5    // ADC1_CH4
#define JOY_BTN_PIN 6   // Digital com INPUT_PULLUP

void setup() {
    // Configuração do botão do joystick
    pinMode(JOY_BTN_PIN, INPUT_PULLUP);

    // Inicialização dos ADCs (opcional, já configurado por padrão)
    analogReadResolution(12); // 12 bits (0-4095)
}
```

**Leitura e Calibração:**

```cpp
void readJoystick() {
    // Leitura dos eixos analógicos
    int x = analogRead(JOY_X_PIN);  // 0-4095
    int y = analogRead(JOY_Y_PIN);  // 0-4095

    // Valores calibrados para KY-023 Funduino Shield
    // Centro: ~2048, Faixa de ativação: ~1500-3500
    if (x < 1500) {
        // Movimento para a esquerda
        PrevPress = true;
    } else if (x > 3500) {
        // Movimento para a direita
        NextPress = true;
    }

    if (y < 1500) {
        // Movimento para cima
        UpPress = true;
    } else if (y > 3500) {
        // Movimento para baixo
        DownPress = true;
    }

    // Leitura do botão (ativação em LOW devido ao INPUT_PULLUP)
    if (digitalRead(JOY_BTN_PIN) == LOW) {
        SelPress = true;
    }
}
```

### 1.4 Valores Esperados e Calibração

**Tabela de Valores Típicos:**

| Posição | Eixo X | Eixo Y | Direção |
| :--- | :--- | :--- | :--- |
| Centro | ~2048 | ~2048 | Repouso |
| Esquerda | 0-1000 | ~2048 | PrevPress |
| Direita | 3000-4095 | ~2048 | NextPress |
| Cima | ~2048 | 0-1000 | UpPress |
| Baixo | ~2048 | 3000-4095 | DownPress |

**Faixas de Ativação (Configuradas):**

- **Ativação:** < 1500 ou > 3500
- **Central:** 1500-3500 (zona morte para evitar falsos positivos)
- **Debounce:** 20ms entre leituras

### 1.5 Integração com o Sistema de Input

O joystick é integrado ao sistema de input através da função `InputHandler()` em `boards/ESP32-S3-WROOM-1-N8R2/interface.cpp`:

```cpp
void InputHandler(void) {
    // ... código existente ...

    // Joystick Navigation - KY-023 Funduino Shield Configuration
    // Valores calibrados para KY-023: ponto central ~2048, faixa de ativação ~1500-3500
#ifdef JOY_X_PIN
    if (JOY_X_PIN >= 0) {
        int x = analogRead(JOY_X_PIN);
        // Centro: ~2048, Limite inferior: < 1500 (esquerda), Limite superior: > 3500 (direita)
        if (x < 1500) { PrevPress = true; AnyKeyPress = true; }
        else if (x > 3500) { NextPress = true; AnyKeyPress = true; }
    }
#endif

#ifdef JOY_Y_PIN
    if (JOY_Y_PIN >= 0) {
        int y = analogRead(JOY_Y_PIN);
        // Centro: ~2048, Limite inferior: < 1500 (cima), Limite superior: > 3500 (baixo)
        if (y < 1500) { UpPress = true; AnyKeyPress = true; }
        else if (y > 3500) { DownPress = true; AnyKeyPress = true; }
    }
#endif
}
```

**ESC:** o joystick não tem botão de voltar. Segurar para a esquerda por 1,5 segundo equivale a
ESC, em todo o firmware.

### 1.6 Troubleshooting

**Problemas Comuns:**

1. **Joystick não responde:**
   - Verificar conexões dos pinos
   - Checar alimentação (3.3V e GND)
   - Testar com multímetro ou serial monitor

2. **Valores incorretos:**
   - Calibrar usando serial monitor para verificar valores reais
   - Ajustar faixas de ativação conforme necessário
   - Verificar resolução ADC (12 bits na ESP32-S3)

3. **Botão não funciona:**
   - Verificar se está configurado como `INPUT_PULLUP`
   - Testar com pullup externo se necessário
   - Verificar debouncing

**Código de Teste:**

```cpp
void setup() {
    Serial.begin(115200);
    pinMode(JOY_BTN_PIN, INPUT_PULLUP);
}

void loop() {
    int x = analogRead(JOY_X_PIN);
    int y = analogRead(JOY_Y_PIN);
    bool btn = digitalRead(JOY_BTN_PIN);

    Serial.printf("X: %d, Y: %d, BTN: %s\n", x, y, btn ? "HIGH" : "LOW");
    delay(100);
}
```

---

## 2. Infravermelho (IR)

Ligação, módulos aceitos e limites: **[ys_irtm_ir_serial.md](ys_irtm_ir_serial.md)**.
Menus e ferramentas: **[ir_advanced_attacks.md](ir_advanced_attacks.md)**.

O código fica em `src/modules/ir/`: `ir_codec.h` (protocolos), `ir_utils` (envio, leitura e
arquivos), `ir_config` (ajustes), `ys_irtm` (módulo serial), `ir_remote` (controles de TV e ar,
universal e repetidor), `custom_ir`, `ir_read`, `TV-B-Gone`, `ir_jammer` e `advanced_ir_atks`.
