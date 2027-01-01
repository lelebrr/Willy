# Infravermelho: configurações

**Infravermelho > Config**. Tudo é gravado na memória interna e vale depois de reiniciar.

| Item | Opções |
|---|---|
| Modo de Operacao | **Padrao**: cada protocolo usa a própria frequência e o próprio duty. **Avancado**: usa os ajustes abaixo |
| Modulo IR | Automático, LED ou YS-IRTM. Veja [ys_irtm_ir_serial.md](ys_irtm_ir_serial.md) |
| Pino IR TX / RX | Padrão da N8R2: 1 e 47 |
| Repeticoes IR TX | Quantas vezes a mais cada sinal é enviado |

## Modo avançado

Só vale com LED e receptor. O YS-IRTM tem frequência e potência fixas.

| Ajuste | Opções | Efeito |
|---|---|---|
| Frequencia | Do protocolo, 36, 38, 40 kHz ou de 30 a 60 kHz | Troca a portadora de **todos** os envios. Deixe "Do protocolo", a não ser que saiba o valor |
| Duty Cycle | Do protocolo, 33%, 50% ou digitado | Mais duty, mais luz e mais calor no LED |
| Preamble | Padrão, 1 ou 3 pulsos | Pulsos curtos antes do sinal, para o receptor ajustar o ganho |
| Filtro Ruido | Desligado, leve, médio ou agressivo | Descarta pulsos menores que 50, 100 ou 200 µs e sinais desconhecidos muito curtos. O agressivo também descarta repetições |
| Modo Potencia | Normal, alto ou boost | Alto: corrente máxima do pino. Boost: corrente máxima e duty de 50% |

Os pinos do ESP32-S3 fornecem no máximo cerca de 40 mA. Para alcance de verdade, o que
resolve é um transistor no LED, não o ajuste de potência.
