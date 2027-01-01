# Infravermelho: arquivos do cartão SD

Copie esta pasta para `/infrared` na raiz do cartão.

| Pasta | Conteúdo |
|---|---|
| `TVs`, `ACs`, `Consoles` | Capturas `.ir` por marca |
| `Universal_TV_Remotes` | Controles universais e listas de desligar |
| `databases` | Os mesmos códigos em JSON, para consulta ou scripts. O firmware não lê |

Os sinais que você gravar vão para `/WillyIR`.

Use em **Infravermelho > IR Custom** (um arquivo) ou **Universal (SD)** (todos de uma vez).

## Formato `.ir` (Flipper Zero)

```
Filetype: IR signals file
Version: 1
#
name: Power
type: parsed
protocol: Samsung32
address: 07 00 00 00
command: 02 00 00 00
#
name: Power_raw
type: raw
frequency: 38000
duty_cycle: 0.330000
data: 9000 4500 560 560 560 1690
```

## Formato de `databases/*.json`

`data` é o valor que a IRremoteESP8266 envia, `bits` é o tamanho e `source` é a captura de onde
o código saiu. Quando as capturas de uma marca divergem, vale o valor mais comum.

O módulo YS-IRTM só envia sinais NEC. Para os outros, use LED IR e receptor: veja
`docs/ys_irtm_ir_serial.md`.

Use só em aparelhos seus ou com autorização.
