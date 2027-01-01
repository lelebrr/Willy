# Willy: menus, funções reais e mudanças do firmware

Atualizado em 01/01/2027. Este documento descreve como os menus estão agora, o que
passou a funcionar de verdade, o que é falso e o que ficou de fora.

> Nada daqui foi testado no aparelho ainda. O que foi conferido foi o código e a
> compilação. A lista do que testar primeiro está no fim.

## 1. Itens marcados com "[falso]"

Um item que começa com `[falso]` aparece em marrom, não executa nada e só mostra o
aviso de que não tem função real. O código que existia por trás dele foi apagado.

| Menu | Itens |
|---|---|
| BadUSB > Atks Avancados | Combo Worm, Delayed Payload, Cred Harvester, LED Exfil, Multi-OS Switcher, HID Timing Atk, Ransomware Sim, Persistent Backdoor |
| RFID > Ataques | NFC Relay MITM, UID Collision, NFC Worm, MSRP Sniffer |
| NRF24 > Ataques | Replay Attack, Impersonation MITM |
| RF > Ataques | TPMS Spoof, Jammer Intermitente, Jammer Contínuo, Jammer Hopper |
| Bluetooth > Ataques Avancados | Mesh Worm, ATT Fuzzer, Adv Jammer, Battery Drain, AirTag Spoof, Long Range Atk, Pairing MITM |
| WiFi > Ataques | Probe Req Flood, Karma Attack, Bad Message, Sleep Attack, SAE Commit Flood, Battery Drain, IoT Exploit Injector, Mesh Disruptor |
| WiFi > Ataques > WPS | Auto All, PIN Brute (Native e Raw), Pixie Dust (Native e Raw), Null PIN Attack |
| GPS > Protocolo | UBX (Binario), porque o rastreador e o wardriving só leem NMEA |

Por que não viraram reais: são ferramentas de ataque que estavam pela metade
(autopropagação, roubo de senha, persistência, interceptação de pagamento, clonagem ao
vivo). Terminá-las criaria capacidade de ataque nova, e essa foi a linha que não
cruzamos. O Cred Harvester era um caso à parte: o script dele capturava de verdade a
senha digitada no computador e a gravava em arquivo. Esse script foi removido.

Para criar outro item assim no código, use `fakeOption("Nome")`, de `core/display.h`.

## 2. Como os menus estão organizados

| Menu | Grupos |
|---|---|
| WiFi | Conectar, AP, Info AP; Escanear e Analisar; Capturar; Ataques; Evil Portal; Ferramentas de Rede; Willygotchi; Recuperar Senha; Config |
| Bluetooth | Escanear; GATT Explorer; Detectores; Teclado e Controle; Spam; Ataques Avancados; iBeacon; Ninebot; Config |
| RF | Ler, Copiar e Enviar; Espectro; Ataques; Config |
| RFID | Ler e Gravar; Ataques; Dispositivos Externos; Config |
| Infravermelho | TV-B-Gone; IR Custom; Ler IR; Jammer IR; Ferramentas Avancadas; Config |
| NRF24 | Informacao; Espectro; Contar Pacotes; Medidor de Sinal; Jammers; Ataques |
| BadUSB | Menu novo na tela principal, com a configuração junto. Antes ficava dentro de Outros |
| Outros | Códigos QR, Orca, Microfone (se houver) e iButton |

### Entraram no menu

- **Ouvir UDP e Cliente UDP**, em WiFi > Ferramentas de Rede.
- **Clicker BLE**, em Bluetooth > Teclado e Controle.
- **Trocar Slot Ativo**, dentro do Chameleon.

### Saíram do menu

- **IR Jammer** dos avançados, que repetia o Jammer IR do menu principal.
- **Cyber Menu (Exp)**. Ele nunca chegava a aparecer. Também não dava para apenas
  ligá-lo: nada no firmware lê os botões dele, então a tela ficaria presa.
- **Config Áudio**, nas placas sem alto-falante, onde a tela abria vazia.
- **Traffic Fingerprint** repetido. Ficou um só, com o nome "Trafego por Tempo".

## 3. O que foi consertado

### Confirmações

`displayMessage()` era um esboço que sempre devolvia 0. Por isso Reset de Fábrica e
Desligar nunca aconteciam, e os menus que pediam "Continuar?" nunca continuavam. Agora
os botões funcionam: a função devolve **0 para o da esquerda, 1 para o do meio e 2 para
o da direita**. Esc equivale ao primeiro botão, que é sempre o "Nao".

Consequência importante: **o Reset de Fábrica agora acontece de verdade.** As configurações
voltam ao padrão, e a versão anterior fica guardada em um arquivo com `bak.` no nome.

### Tela, arquivos e energia

Várias funções da tela tinham virado esboço. Foram restauradas do histórico do git:

- **Lista de arquivos**: o navegador só mostrava o nome selecionado. Agora mostra a lista.
- **Tela que apagava e não voltava**: cerca de 15 segundos depois de ligar, com o tempo de
  tela padrão, ela apagava e nada a acendia. Agora qualquer tecla acende, e esse primeiro
  toque só acende a tela, sem escolher nada.
- **Brilho**: 100% usava só 39% da força da luz. Agora vai até o máximo.
- **Barra de status**: mostra SD, GPS, WiFi, WebUI, Bluetooth e WireGuard conforme o estado
  real, e o relógio quando a hora está acertada. Antes era um texto fixo.
- **Desligar**: mostrava "Not available". A placa não tem chave de energia, então ele apaga
  a tela e entra no sono mais profundo. Só o botão RESET religa.
- **Deep Sleep**: também mostrava "Not available". Agora o botão do joystick acorda o
  aparelho, que reinicia.

### Imagens

JPG, GIF, BMP e PNG voltaram a ser desenhados. O código original estava no histórico do
git e tinha sido trocado por funções vazias. Isso vale para "Ver Imagem" nos arquivos,
para a imagem de início, para os temas e para os scripts JS. O PNG gera uma cópia pronta
em uma pasta `tmp` ao lado do arquivo, para abrir mais rápido na próxima vez.

### Infravermelho

| Antes | Agora |
|---|---|
| Stealth Blaster enviava sempre o mesmo código | **Repetir Comando** envia o comando escolhido ou um código NEC digitado |
| DB Brute Force ignorava a marca | **Testar Marca** envia todos os comandos de TV da marca: Samsung, LG, Sony, Panasonic ou Philips |
| Multi-IR só aceitava uma TV | **Varias TVs** deixa marcar várias e envia Power para todas |
| Device Predictor mostrava uma "confiança" inventada | **Identificar Marca** mostra só o que o protocolo do sinal permite saber |
| Waveform mostrava o tempo pela metade | O tempo agora está em microssegundos reais |

Em 01/01/2027 o infravermelho foi refeito:

- **Módulo YS-IRTM funciona**: o firmware gerava os pulsos como se houvesse um LED no pino, e
  com esse módulo nada era enviado. Ele agora é detectado. Só faz NEC; o resto pede LED IR e
  receptor, e o firmware avisa. Veja [ys_irtm_ir_serial.md](ys_irtm_ir_serial.md).
- **Arquivos `.ir`**: os 4.524 sinais decodificados de `sd_files` foram conferidos, ida e volta,
  com a própria biblioteca de infravermelho.
- **Config > Modo de Operacao** mudava a tela, mas não o sinal. Agora vale e fica gravado.
- **Funções novas**: Controle de TV, Controle de Ar, Universal (SD), Repetidor IR e
  Config > Modulo IR.
- **WiFi Remote** pede o usuário e a senha da WebUI e mostra os `.ir` do cartão.
- **Bancos em `infrared/databases`** tinham códigos inventados ou trocados. Foram refeitos com as
  capturas reais. O firmware não lê esses arquivos; ele usa os `.ir`.
- **Sair das telas**: o joystick não gerava ESC. Segurar para a esquerda por 1,5 segundo agora é
  ESC em todo o firmware.

Lista completa em [ir_advanced_attacks.md](ir_advanced_attacks.md).

### RFID

- **Emular URL**: o PN532 se comporta como uma tag NFC com a URL que você digitar.
  Substitui o NDEF Exfil, que não respondia ao celular.
- **Testar Chaves Padrao** junta MIFARE Rainbow e Mifare Brute, que faziam o mesmo. Testa as
  chaves de fábrica e as suas em todos os setores, chaves A e B, com PN532 ou RC522.
- As ferramentas usam o módulo escolhido na configuração e avisam quando o PN532 não
  responde. Antes, seguiam em frente como se ele estivesse lá.

Revisão completa em 01/01/2027, compilada, mas ainda não testada no aparelho:

| Antes | Agora |
|---|---|
| Um setor sem chave conhecida interrompia a leitura | Os outros setores são lidos, e o arquivo guarda o número real de cada bloco |
| A MIFARE Classic só abria com as chaves A e B conhecidas | Basta uma das duas |
| A gravação não era conferida | Cada bloco gravado é lido de volta |
| Nos setores grandes da MIFARE 4K, blocos de dados eram pulados | Só o bloco de chaves de cada setor é pulado |
| O módulo RFID tinha uma leitura simulada | A simulação saiu |
| O SRIX tinha uma gravação simulada no código | Só existe a gravação real, conferida |
| O leitor de 125 kHz recusava IDs com o byte FF | Aceita, e mostra também o número decimal |
| O Fuzzer não ativava o cartão | Ativa, conta as respostas e salva um relatório |

- **Ver conteudo** é novo: mostra os blocos e o texto ou link NDEF na tela.
- **Copiar tag** é novo: grava UID, dados e chaves na tag nova e diz na tela o que a tag nova
  não aceitou. A original fica salva no cartão SD.
- **Dicionário no cartão SD**: `/WillyRFID/dicionario.dic`, usado em Testar Chaves Padrao.
- **Escrever NDEF > WiFi** é novo: o Android encosta na tag e oferece a conexão.
- **Live Injection, Skimmer Hunter e UID Obfuscator** deixaram de ser `[falso]`.
- **Ciclo de Slots** voltou, no menu do Chameleon.
- PN532 BLE e PN532 UART: menus em português e sem itens repetidos.

### WiFi

- **Mapa de Canais** (antes Visual Heatmap): a posição era sorteada. Agora o eixo
  horizontal é o canal e o vertical é a força do sinal.
- **Trafego por Tempo**: o contador ficava sempre em zero. Agora conta os pacotes.
- Channel Analyzer, Packet Counter, Detect Pwnagotchi e SAE Commit Capture usavam números
  sorteados. Agora capturam o tráfego do ar.
- ARP Scan usa o mesmo scanner do "Escanear Hosts".

### NRF24 e RF

- Fingerprint virou **Contar Pacotes** e Geo-Locator virou **Medidor de Sinal**, que é o
  que eles fazem. O medidor indica apenas se o sinal está acima ou abaixo de -64 dBm.
- O aviso "DEMO EDUCACIONAL" saiu das funções que transmitem de verdade e deu lugar a
  "Transmissao RF real".
- **Stealth Exfil do NRF24** envia o SSID, a senha do AP e o MAC deste aparelho pelo ar,
  sem criptografia. Agora ele explica isso e pede confirmação.

### Varredura geral (01/01/2027)

- **Joystick da N8R2**: nada nele gerava Esc, então muitas telas prendiam até o reset. Agora
  segurar o botão por 0,6 s ou a alavanca para a esquerda por 1,5 s é Esc. "Calibrar
  Joystick" passou a gravar o centro de verdade. Sem joystick ligado, ele não é mais lido.
- **Arquivos**: clicar numa pasta só abria as opções dela. Agora a primeira é "Abrir Pasta".
- **Relógio**: a hora era inventada (20 de junho) quando não havia NTP. Agora vem do DS3231,
  do NTP ou de você. Sem nenhum deles, o relógio mostra "--:--:--".
- **Teste ao ligar**: mostra o tamanho real do cartão e usa "[??]" no que não dá para verificar.
- **CC1101**: o firmware escolhia o módulo de RF da M5Stack, nos pinos do I2C. O padrão agora é
  o CC1101. Uma configuração antiga salva no aparelho é corrigida uma única vez.
- **Pinos dos rádios**: CC1101 e NRF24 saíram do barramento da tela e do cartão. Agora usam
  SCK 41, MOSI 42 e MISO 2, e o GDO0 do CC1101 é o 7 (o 33 não existe no módulo).
  A "Config" do NRF24 também dava o mesmo CS aos dois rádios; cada um ficou com o seu.
- **Cartão e tela**: o cartão reabria o barramento que a tela já usava, o que podia travar a
  tela ao ligar. Agora os dois usam o mesmo objeto SPI.
- **Ping Scan**: testava só a porta 80. Agora faz ping ICMP na faixa /24 do roteador.
- **WPS Scan**: marcava toda rede WPA. Agora lista só as que anunciam WPS.
- **WireGuard**: dizia "Connected!" sem conferir e mostrava a chave privada na porta serial.
  Agora confere o arquivo, a hora e a criação do túnel. Ele não confirma se o servidor respondeu.
- **GPS**: protocolo, modo de energia e filtro de sinal agora são enviados no formato da u-blox.
- **USB (cartão como pendrive)**: não recusa mais gravação quando o cartão está quase cheio.
- **Stealth Exfil (BLE)**: usa a codificação escolhida; antes era sempre Base64.
- **AirTag Monitor**: contava qualquer aparelho da Apple. Agora conta só sinais Find My.
- **Benchmark** (porta serial): não mede mais módulos ausentes nem inventa uso de CPU.
- **Bateria por Bluetooth**: a placa não mede bateria, então não anuncia mais 0%.

### Código sem uso removido

Saíram a resposta e a forma de onda de infravermelho sorteadas e um ícone incompleto. O
módulo de aprendizado de máquina dizia que salvava modelos e informava 85% de acerto fixo.
Ele agora informa que não salva, e o número foi retirado.

## 4. WiFi e Bluetooth: funções novas

- **Captura de PMKID** no sniffer, gravada em `/WillyPCAP/pmkid/pmkid.hc22000`, no formato
  22000 do hashcat, sem repetir o mesmo AP.
- **GATT Explorer**: conecta a um aparelho BLE, lista serviços e características e lê os
  valores.
- **Mesh Worm e Disc Flood**: o tempo de busca estava na unidade errada (segundos no
  lugar de milissegundos). O Mesh Worm depois virou `[falso]`.

Comandos novos pela porta serial:

| Comando | O que faz |
|---|---|
| `scan` | Lista as redes WiFi |
| `deauth <bssid> <canal> [quantidade]` | Envia pacotes de deauth; o padrão é 100 |
| `blescan` | Lista os aparelhos BLE |
| `blespam [quantidade]` | Envia anúncios BLE; o padrão é 50 |

## 5. Base do firmware

- **Menus que não abriam**: `loopOptions()` também tinha virado esboço. A navegação foi
  restaurada. Segurar para a esquerda sai do submenu.
- **RadioLib 8.0.0** no LoRa e **RF24 1.6.2** no NRF24.
- **LTO desligado**: não reduzia o tamanho e deixava a compilação mais lenta.
- **Cartão SD**: o firmware procura o cartão ao ligar e usa o que encontrar. Sem cartão,
  o aparelho liga normalmente.
- **Logs no SD**: são gravados em blocos, no máximo a cada 3 segundos, porque o cartão
  divide o barramento com a tela. Se o aparelho travar, perdem-se até uns 3 segundos.

### Onde cada coisa é gravada

| Com cartão SD | Sempre na memória interna |
|---|---|
| Capturas, logs e arquivos das ferramentas | Configurações e calibração do toque |

Sem cartão, os arquivos também vão para a memória interna. As configurações ganham uma
cópia no cartão quando ele está presente.

## 6. O que ficou de fora

- **Terminar os itens `[falso]`**, pelo motivo da seção 1.
- **Reverse Shell**: o código existe, mas abre uma rede WiFi sem senha com controle remoto
  de computador. Continua fora do menu.
- **Handshake de 4 vias para o formato 22000 na própria placa**: o arquivo pcap é gravado e
  a conversão é feita no computador.
- **Jammers de NRF24 e de infravermelho**: continuam no menu, porque o pedido citou só os
  de RF. No Brasil, bloquear radiocomunicação de propósito pode ser crime, e isso
  vale também para o NRF24.
- **Toque na placa N8R2**: o firmware dessa placa não lê o toque durante o uso, só o
  joystick. Ligar isso sem testar poderia gerar toques fantasmas e travar a navegação.
- **Refatoração de arquivos grandes**: adiada até os testes no aparelho.

## 7. O que testar primeiro no aparelho

1. Abrir cada menu da tela principal e voltar com Esc.
2. Deixar a tela apagar sozinha e acendê-la com o joystick. Depois, Config > Energia:
   "Desligar" (RESET religa) e "Deep Sleep" (o botão do joystick acorda).
3. Em Config, calibrar o joystick, reiniciar e ver se o centro continua certo.
4. Com o DS3231 ligado, acertar a hora, desligar da energia e ver se ela volta.
5. Conferir se os itens `[falso]` aparecem em marrom e só mostram o aviso.
6. Abrir um JPG, um PNG, um BMP e um GIF em Arquivos.
7. RFID > Ler e Gravar > Emular URL, com um celular Android e um iPhone.
8. Infravermelho > Config > Modulo IR, para ver o módulo detectado. Depois, Controle de TV e
   Ler IR.
9. Deixar o Reset de Fábrica por último, porque ele zera as configurações.

## 8. Para quem mexe no código

- Diálogo com botões e itens falsos: `src/core/display.cpp`
- Desenho de imagens: `src/core/display_images.cpp`
- Menus: `src/core/menu_items/`
- Mapa de memória das tags: `src/modules/rfid/tag_layout.h`. O teste roda no computador:

```
g++ -std=gnu++17 tools/test_tag_layout.cpp -o test_tag_layout && ./test_tag_layout
```

- Tag NFC com URL: `src/modules/rfid/ndef_t4t.h`. O teste é feito pelo compilador:

```
xtensa-esp32s3-elf-g++ -std=gnu++20 -fsyntax-only tools/test_ndef_t4t.cpp
```
