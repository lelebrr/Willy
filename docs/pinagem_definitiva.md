# Pinagem definitiva do Willy

Placa: ESP32-S3-DevKitC-1, módulo WROOM-1 **N8R2**. Escrito em 2027-01-01.

**Estado:** é um plano. Saiu da leitura do código e dos manuais. Nada foi compilado, gravado ou medido com esta pinagem. O firmware atual **ainda usa os pinos antigos**: não ligue o CC1101, o NRF24 nem o RC522 por esta tabela antes de gravar um firmware com as mudanças da seção 5.

## 1. Antes de soldar, confira duas coisas

1. **O que está gravado na tampa metálica do módulo.** Precisa ser `N8R2`. Se for `N16R8` ou outro `R8`, os GPIO 35, 36 e 37 são da PSRAM e não podem ser usados [1]. Por isso eles só recebem itens opcionais: o resto do plano continua válido.
2. **Em que pino está o LED RGB.** A Espressif documenta a v1.0 (GPIO48) e a v1.1 (GPIO38) [2][3]. **Não encontrei nenhuma v1.3 oficial**, então "v1.3 usa o 48" não está comprovado. Teste com um exemplo de blink RGB, só com a placa. Se o LED acender pelo 38, troque os dois: CS do microSD no 48 e LED no 38.

## 2. Mapa de pinos

São dois barramentos SPI separados: um para tela, toque e cartão, outro para os rádios. Assim o rádio não disputa o barramento com o cartão e a tela. O S3 tem exatamente dois SPI de uso geral, então não há um terceiro.

### Barramento 1: tela, toque e microSD

| GPIO | Liga em | Por quê |
|---|---|---|
| 12 | SCK da tela, T_CLK do toque, SCK do SD | Já é o do código |
| 11 | MOSI da tela, T_DIN do toque, MOSI do SD | Já é o do código |
| 13 | T_DO do toque, MISO do SD | **Não ligue o SDO/MISO da tela** (seção 6) |
| 10 | CS da tela | Exclusivo; hoje colide com o CS do RC522 |
| 9 | DC da tela | Já é o do código |
| 14 | RESET da tela | Já é o do código |
| 3 | Backlight (LED), via transistor | É strapping, mas só escolhe a origem do JTAG; aceitável como saída |
| 15 | T_CS do toque | Já é o do código |
| sem pino | T_IRQ do toque | O firmware usa -1; deixe solto |
| 38 | CS do microSD | Já é o do código (veja o teste do LED na seção 1) |

### Barramento 2: rádios (e RC522, se existir)

| GPIO | Liga em | Por quê |
|---|---|---|
| 41 | SCK do CC1101 e do NRF24 | Reservado para um microfone que o firmware não compila |
| 42 | MOSI do CC1101 e do NRF24 | Idem |
| 2 | MISO (SO) do CC1101 e do NRF24 | Idem |
| 18 | CSN do CC1101 | Já é o do código |
| **7** | **GDO0 do CC1101** | Substitui o 33, que não existe no módulo |
| sem pino | GDO2 do CC1101 | O firmware só usa o GDO0; fica -1 |
| 16 | CSN do NRF24 | Já é o do código |
| 21 | CE do NRF24 | Já é o do código |
| sem pino | IRQ do NRF24 | Não usado |

### I2C, seriais, IR e controle

| GPIO | Liga em | Por quê |
|---|---|---|
| 8 | SDA: PN532 (0x24), DS3231 (0x68), PAJ7620 (0x73) | Endereços diferentes, convivem |
| 17 | SCL dos mesmos módulos | Já é o do código |
| 40 | RX do GPS (TX do ESP) | Já é o do código |
| 39 | TX do GPS (RX do ESP) | Já é o do código |
| 1 | Transmissão IR: RXD do YS-IRTM **ou** base do transistor do LED IR | Um ou outro, nunca os dois |
| 47 | Recepção IR: TXD do YS-IRTM **ou** OUT do VS1838B | Um ou outro; atenção aos 5 V (seção 6) |
| 4 | Joystick VRx | ADC1, funciona com Wi-Fi ligado |
| 5 | Joystick VRy | ADC1 |
| 6 | Joystick SW | Também acorda do deep sleep |
| 48 | LED RGB da própria placa | Não ligue nada aqui |

### Grupo opcional: 35, 36 e 37

Não cabe tudo. Escolha **uma** linha:

| Opção | 35 | 36 | 37 | Comentário |
|---|---|---|---|---|
| **A (recomendada)** | CS do RC522 | iButton | livre | Atende funções que o firmware já tem |
| B | CS do 2º NRF24 | iButton | CE do 2º NRF24 | Hoje o 2º rádio só aparece no autoteste, sem função |
| C | BCLK | WS | SD do microfone INMP441 | O microfone não é compilado hoje; exige código |

**Minha opinião sobre o RC522:** com o PN532 instalado, ele é redundante. O PN532 faz a leitura e a gravação das mesmas tags e fala I2C, sem ocupar o SPI. Se você ainda não tem o RC522, não compre, e deixe o 35 livre.

## 3. Pinos que não devem ser usados

| GPIO | Motivo |
|---|---|
| 0 | Strapping e botão BOOT: em nível baixo ao ligar, a placa entra em modo de gravação. **É o padrão atual do iButton no código** |
| 45 | Strapping: escolhe a tensão da flash |
| 46 | Strapping: participa do modo de boot |
| 19, 20 | USB nativo (gravação, serial e BadUSB) |
| 43, 44 | UART0, ligados ao conversor USB da placa |
| 26 a 32 | Flash e PSRAM |
| 33, 34 | **Não saem do módulo WROOM-1** [1] |
| 22 a 25 | Não existem no S3 |

Nenhum pino usado neste plano é "só entrada". Os pinos 39 a 42 são os do JTAG externo; usá-los só impede um depurador externo, e o USB nativo continua funcionando.

## 4. Conflitos que existem hoje

1. **CC1101 GDO0 no 33 e GDO2 no 34.** Esses pinos não existem na placa; o CC1101 não funcionaria.
2. **`DEFAULT_RF_MODULE` não está definido.** O firmware assume um módulo simples nos pinos 8 e 17, que são o I2C. Usar o RF reiniciaria os pinos do PN532.
3. **RC522 com CS no 10**, o mesmo CS da tela.
4. **iButton no 0**, o pino de boot.
5. **O autoteste toma o SPI da tela.** `willy_selfcheck.cpp` abre o segundo SPI nos pinos 12/13/11, que já são da tela. Pela leitura do núcleo Arduino 3.3.9, isso solta os pinos e para o barramento da tela. Efeito provável: tela congelada no item do CC1101. Não testado.
6. **O cartão SD reabre o SPI da tela.** `sd_functions.cpp` inicia `sdcardSPI` com o mesmo SPI e os mesmos pinos já abertos pela tela. Pela mesma leitura, isso pode parar o barramento logo no boot. Não testado, e é o mais grave se confirmar, porque não depende de nenhum rádio.
7. **41, 42 e 2 reservados para um microfone** que o build não compila.
8. **43/44 disputados** por RFID 125 kHz, PN532Killer, CH9329, NRF por UART e pelo conversor USB da placa. Ficam fora deste plano.
9. **Documentos antigos se contradizem.** `docs/pinout_master_s3_n8r2.md` e `docs/willy_hardware_bible.md` dizem "sem conflitos", mas usam 33/34 e divergem no 36/37 e na tensão da tela. Não solde por eles.

## 5. O que mudar no firmware

Ainda não foi feito. Fica para a etapa que cuida do código.

**`platformio.ini`, `[env:willy_release]`, e os mesmos padrões em `pins_arduino.h` da N8R2:**

```ini
; Nos macros SCK/MOSI/MISO do CC1101 e do NRF24: 41 / 42 / 2
; CC1101: GDO0 = 7 e GDO2 = -1 (nos dois nomes, com e sem _PIN)
-DDEFAULT_RF_MODULE=1        ; CC1101 por SPI
-DSPI_SCK_PIN=41
-DSPI_MOSI_PIN=42
-DSPI_MISO_PIN=2
-DSPI_SS_PIN=35              ; RC522, deixa de ser o CS da tela
```

Tela, toque, SD, joystick, I2C, GPS e IR ficam como estão. Na opção A, saem as definições do 2º NRF24 (35/37). Saem também as do I2S (41/42/2).

**Código:**

- `sd_functions.cpp`: quando o SD divide os pinos com a tela, usar direto `tft.getSPIinstance()`, sem `sdcardSPI.begin()`.
- `rf_utils.cpp` e `nrf_common.cpp`: já escolhem o segundo SPI (`CC_NRF_SPI`) quando os rádios têm MOSI próprio. Não precisam mudar.
- `willy_selfcheck.cpp`: passa a ser seguro com os rádios em pinos próprios. Remover ou condicionar a sonda do 2º NRF24, que mexeria no 35 e no 37.
- `RFID2.cpp` (RC522): usar `CC_NRF_SPI`, e não o `SPI` global. Os dois são o mesmo periférico, e abrir duas vezes cai no problema do item 6 acima.
- `configPins.h`: iButton de 0 para 36.
- `interface.cpp`: não chamar `pinMode` quando o pino for -1.
- Lista de pinos RF TX/RX: hoje oferece 8 e 17, que são o I2C.

**No aparelho, depois de gravar:** os pinos ficam salvos em `/willyPins.conf` e **vencem os novos padrões**. Se a placa já ligou alguma vez com o Willy, restaure a configuração de fábrica no menu Config. O código renomeia o arquivo na memória interna e no cartão. Sem isso, o firmware novo continua usando os pinos antigos.

## 6. Cuidados elétricos

- **Nenhum sinal acima de 3,3 V em GPIO.** O limite de entrada é a alimentação mais 0,3 V [4].
- **YS-IRTM:** o TXD pode sair em 5 V. Não achei um datasheet que garanta 3,3 V. Meça, ou use divisor: 1 kΩ do TXD ao GPIO47 e 2 kΩ do GPIO47 ao GND. Ele só fala NEC; TV de outras marcas e ar-condicionado exigem LED IR com transistor e VS1838B.
- **VS1838B, joystick e GPS:** alimente o joystick e o VS1838B em 3,3 V, não em 5 V. No GPS, meça o TX antes de ligar.
- **CC1101, NRF24 e RC522:** somente 3,3 V. 5 V queima os módulos.
- **Regulador separado de 3,3 V para os rádios**, com GND comum, principalmente com NRF24 PA+LNA. Coloque 10 µF e 100 nF junto de cada rádio. Nunca una a saída desse regulador ao pino 3V3 da placa.
- **Uma fonte só para a placa:** USB, pino 5V ou pino 3V3. A Espressif diz que são mutuamente exclusivos [2]. Use fonte de pelo menos 500 mA para a placa, mais os módulos.
- **Antena nos rádios antes de transmitir.**
- **Backlight:** se o módulo não tiver transistor próprio, use um NPN ou MOSFET. Não alimente o LED direto do GPIO3.
- **SDO da tela desconectado.** O TFT_eSPI avisa que algumas telas não soltam essa linha quando o CS está alto (o aviso é explícito para a ILI9488) [5]. Não achei leitura de pixels no código, então nada se perde.
- **Módulo microSD:** alguns também não soltam o MISO. Se o toque falhar só com o cartão ligado, suspeite dele. Use um módulo de 3,3 V direto, sem conversor de nível.
- **Resistor de 10 kΩ para 3,3 V em cada CS** (10, 15, 38, 18, 16 e 35). Os pinos oscilam por cerca de 60 µs ao ligar [4].
- **I2C:** pull-up para 3,3 V, nunca 5 V. Vários módulos já trazem o resistor.
- **PN532 em I2C:** chave 1 ON, chave 2 OFF.
- **iButton:** pull-up de 4,7 kΩ do GPIO36 para 3,3 V.
- **SPI curto:** fios de até uns 10 cm (regra prática).

## 7. O que não cabe junto

- RC522 com iButton, 2º NRF24 e microfone: disputam 35/36/37.
- YS-IRTM e LED IR com VS1838B ao mesmo tempo: disputam 1/47.
- **Uso simultâneo, mesmo com pinos próprios:** GPS, YS-IRTM e RFID 125 kHz usam a mesma UART1 no código. Podem ficar soldados, mas funcionam um de cada vez.
- CC1101 e NRF24 dividem o barramento 2: ficam soldados juntos e operam um de cada vez.
- LoRa e Ethernet W5500: sem pinos.
- Medir bateria: sem pino ADC1 livre, e o firmware não mede.

## 8. Ordem de montagem

Ligue primeiro em protoboard, teste cada etapa e só então solde.

1. Placa sozinha: tampa do módulo, LED RGB, firmware com as mudanças, restaurar pinos.
2. Tela e backlight. 3. Toque. 4. microSD: **reiniciar 10 vezes** e ver se a tela não congela (confirma ou derruba o conflito 6).
5. Joystick. 6. PN532. 7. CC1101. 8. NRF24, com o cartão em uso ao mesmo tempo.
9. GPS. 10. IR. 11. Opcionais.

Sem energia, antes de ligar: teste com o multímetro se não há curto entre 3,3 V, 5 V e GND.

## Fontes

- [1] [Datasheet do ESP32-S3-WROOM-1](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.html)
- [2] [Guia da DevKitC-1 v1.1](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html)
- [3] [Guia da DevKitC-1 v1.0](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.0.html)
- [4] [Datasheet do ESP32-S3](https://documentation.espressif.com/ESP32-S3_Datasheet_En.html)
- [5] [User_Setup.h do TFT_eSPI](https://github.com/Bodmer/TFT_eSPI/blob/master/User_Setup.h)
- Núcleo Arduino 3.3.9: `esp32-hal-spi.c`, `esp32-hal-periman.c`. Os valores de resistores, capacitores e regulador são prática comum ou vêm dos documentos do projeto, não dos manuais acima.
