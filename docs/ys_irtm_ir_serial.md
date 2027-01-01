# Módulo de infravermelho: YS-IRTM ou LED + receptor

O firmware aceita dois tipos de hardware nos mesmos pinos (GPIO 1 envia, GPIO 47 recebe):

| | YS-IRTM (serial) | LED IR + receptor (VS1838B, TSOP) |
|---|---|---|
| Protocolos | Só NEC de 32 bits, a 38 kHz | Todos os da IRremoteESP8266 e sinais RAW |
| Serve para | LG e outras marcas que usam NEC | TV-B-Gone, ar-condicionado, Samsung, Sony, Philips, Panasonic, repetidor, jammer |
| Alimentação | 5 V | Receptor em 3,3 V; LED com transistor |

**Com o YS-IRTM, tudo o que não é NEC fica indisponível.** É um limite do módulo: o
microcontrolador dele só codifica NEC. O firmware avisa na tela em vez de fingir que enviou.

## Qual está ligado

Em **Infravermelho > Config > Modulo IR**:

- **Automático**: na primeira vez que o infravermelho é usado, o firmware manda um comando
  serial inofensivo. Se o módulo responder, é um YS-IRTM; se não, o firmware usa LED e receptor.
- **LED** ou **YS-IRTM**: fixa a escolha.

Até 2027-01-01 o firmware sempre gerava os pulsos no pino, como se houvesse um LED. Com um
YS-IRTM ligado, nada era enviado nem lido.

## Ligação do YS-IRTM

| Pino do módulo | ESP32-S3 |
|---|---|
| GND | GND |
| VCC | 5 V |
| RXD | GPIO 1 |
| TXD | GPIO 47, **com divisor de tensão ou conversor de nível** |

> Os pinos do ESP32-S3 não aceitam 5 V. Meça o TXD do módulo: se ele sair em 5 V, use um
> divisor, por exemplo 1 kΩ do TXD ao GPIO 47 e 2 kΩ do GPIO 47 ao GND.

## Ligação do LED e do receptor

- **LED IR (940 nm)**: o pino sozinho dá pouco alcance. Use um transistor NPN (2N2222):
  GPIO 1 > resistor de 1 kΩ > base; emissor no GND; LED em série com um resistor entre o
  5 V e o coletor.
- **Receptor de 38 kHz**: OUT no GPIO 47, VCC em 3,3 V, GND no GND.

## Protocolo serial do YS-IRTM

9600 bps, 8N1.

| Comando | Bytes | Resposta |
|---|---|---|
| Enviar NEC | `FA F1 <end. baixo> <end. alto> <comando>` | `F1` |
| Definir 9600 bps (usado para detectar) | `FA F3 02 00 00` | `F3` |
| Código recebido | - | `<end. baixo> <end. alto> <comando>` |

Referência: [micropython-ys-irtm](https://github.com/mcauser/micropython-ys-irtm)
