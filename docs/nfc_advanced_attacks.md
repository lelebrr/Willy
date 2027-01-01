# NFC / RFID: ferramentas do Willy

> Use só em cartões e leitores seus ou com autorização. Nada desta página foi testado no
> aparelho ainda; a lógica de leitura e gravação foi testada com tags simuladas.

## Ler e Gravar

| Opção | O que faz | Módulo |
|---|---|---|
| Ler tag | Lê o que as chaves conhecidas abrirem; mostra, salva, clona o UID, grava e confere | PN532 ou RC522 |
| Escanear tags | Lista os UIDs que passam pelo leitor e salva a lista | PN532 ou RC522 |
| Carregar arq | Abre um dump salvo para gravar ou conferir | PN532 ou RC522 |
| Apagar dados | Zera os blocos de dados | PN532 ou RC522 |
| Escrever NDEF | Grava texto ou URL | PN532 ou RC522 |
| Emular URL | Responde ao celular como uma tag com a URL digitada | PN532 |
| Ler EMV | Lê os dados públicos do cartão de pagamento | PN532 |
| Ler 125kHz | Lê o ID de crachás EM4100 | Leitor serial de 125 kHz |
| Ferramenta SRIX | Lê e grava tags SRIX4K | PN532 em I2C |

## Ataques

- **Testar Chaves Padrao**: testa as chaves de fábrica e as suas (Config > Add Chave MIF) em
  todos os setores da MIFARE Classic, chaves A e B, e mostra as que abriram. É um dicionário:
  não quebra chave desconhecida.
- **APDU Fuzzer**: envia comandos aleatórios a um cartão ISO 14443-4, conta as respostas e
  salva um relatório em `/WillyRFID/Scans`. Os comandos de PIN são pulados para não bloquear
  o cartão. Mesmo assim, não use num cartão que faça falta.

Os itens marrons com `[falso]` não têm função: NFC Relay MITM, UID Collision, Live Injection,
Skimmer Hunter, UID Obfuscator, NFC Worm e MSRP Sniffer.

## Dispositivos externos

Chameleon Ultra, Amiibolink, PN532 BLE e PN532 UART (PN532Killer).

## Limites conhecidos

- Trocar o UID exige uma tag "magic". O Chameleon só clona UID de 4 bytes em magic Gen1a.
- O PN532 BLE não salva leitura incompleta de MIFARE Classic, porque o formato `.bin` não
  guarda o número do bloco.
- A SRIX512 não é suportada: a leitura espera os 128 blocos da SRIX4K.

## Hardware

PN532 em I2C: **SDA no GPIO 8, SCL no GPIO 17**. Detalhes em [nfc_pn532.md](nfc_pn532.md).
