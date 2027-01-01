# Infravermelho: menus e ferramentas

O que cada item faz de verdade. Ligação dos módulos e limites de cada um:
[ys_irtm_ir_serial.md](ys_irtm_ir_serial.md). Ajustes: [ir_advanced_config.md](ir_advanced_config.md).

Use só em aparelhos seus ou com autorização.

**Para sair de qualquer tela, segure o joystick para a esquerda por 1,5 segundo (ESC).**

## Menu principal

| Item | O que faz | Com YS-IRTM |
|---|---|---|
| TV-B-Gone | Envia os códigos de desligar TVs, por região | Não |
| Controle de TV | Ligar, volume, mudo, canal e entrada: Samsung, LG, Sony, Panasonic, Philips e Toshiba | Só LG e Toshiba |
| Controle de Ar | Liga, desliga e ajusta temperatura, modo e vento. "Detectar pelo controle" aprende a marca com uma tecla do controle original | Não |
| Universal (SD) | Envia o mesmo botão de todos os `.ir` do cartão, um por vez, e salva o que funcionou | Só sinais NEC |
| IR Custom | Abre arquivos `.ir`, lista os botões e envia | Só sinais NEC |
| Ler IR | Captura sinais. Cima/baixo alterna entre decodificado e RAW | Só NEC |
| Repetidor IR | Recebe um sinal e o envia de novo, mais forte | Não |
| Jammer IR | Portadora contínua ou varrida | Não |

## Ferramentas Avancadas

| Item | O que faz |
|---|---|
| IR Fuzzer | Envia códigos válidos ao acaso de NEC, Samsung, Sony, RC5 e RC6. Quem vê se o aparelho reagiu é você; os últimos códigos podem ser salvos |
| Pattern Learner | Captura, mede os tempos e salva o sinal. Mostra cabeçalho, pulsos e número de bits |
| Anti-Replay | Reenvia um sinal com tempos levemente variados. **Não** contorna códigos rotativos |
| WiFi Remote | Página web, na rede em que o aparelho estiver, com os botões dos `.ir`. Pede o usuário e a senha da WebUI |
| Repetir Comando | Repete um código LG ou NEC digitado a cada meio segundo |
| Identificar Marca | Mostra só o que o protocolo permite saber. NEC é usado por muitas marcas, então ele não adivinha |
| Testar Marca | Envia todos os comandos de TV da marca |
| Varias TVs | Envia Power para as marcas marcadas |
| Waveform View | Desenha o sinal capturado, com os tempos em microssegundos |

O infravermelho não tem retorno: nenhuma ferramenta sabe se o aparelho obedeceu.

## Arquivos

| Pasta | Conteúdo |
|---|---|
| `/infrared` | Bibliotecas de códigos (copie de `sd_files/infrared`) |
| `/WillyIR` | Sinais lidos, aprendidos e salvos |

Tudo vai para o cartão SD. Sem cartão, o firmware avisa e usa a memória interna.

Formato do Flipper Zero, decodificado ou RAW: NEC, NECext, NEC42, NEC42ext, Samsung32,
Pioneer, SIRC, SIRC15, SIRC20, RC5, RC5X, RC6, Kaseikyo e RCA. Os protocolos que o Flipper
não tem são salvos com o nome da IRremoteESP8266.

> Sinais com mais de 32 bits salvos por versões antigas tinham os bytes em ordem trocada.
> Se um deles não funcionar, leia o controle de novo.

## Teste do codificador no computador

O comando está no começo de `tools/test_ir_codec.cpp`. Ele codifica e decodifica todos os
sinais de `sd_files` com a própria IRremoteESP8266.
