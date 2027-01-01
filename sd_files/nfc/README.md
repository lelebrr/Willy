# NFC/RFID: arquivos de tag

Dumps de tags no formato que o Willy lê e grava. Use só com tags suas ou com autorização.

## Arquivos

| Arquivo | Tag | Conteúdo |
|---|---|---|
| `rickroll.rfid` | NTAG215 | Link do Rickroll |
| `bruce_repo.rfid` | NTAG215 | Link do repositório do Bruce |

O que você salvar no aparelho vai para `/WillyRFID` no cartão SD (ou na memória interna,
sem cartão). Os relatórios vão para `/WillyRFID/Scans`.

## Como usar

- **Ler e salvar:** RFID > Ler e Gravar > Ler tag. Abra o menu para ver o conteúdo ou salvar.
- **Gravar um arquivo:** Carregar arq, escolha o arquivo e use Gravar dados. Cada bloco é
  lido de volta para conferir.
- **Conferir:** Verificar tag compara a tag com o arquivo carregado.
- **Clonar UID:** só funciona em tag "magic" que aceite trocar o UID.
- **Emular uma URL:** Emular URL, com o PN532.

## Formato

```
Filetype: Willy RFID File
Version 1
Device type: NTAG215
# UID, ATQA and SAK are common for all formats
UID: 04 D4 39 0D 11 01 89
SAK: 00
ATQA: 00 44
# Memory dump
Pages total: 135
Page 0: 04 D4 39 61
```

Nas MIFARE Classic, cada linha é um bloco de 16 bytes, com o número real do bloco. Um bloco
que não pôde ser lido fica fora do arquivo.

Detalhes das ferramentas: [nfc_advanced_attacks.md](../../docs/nfc_advanced_attacks.md).
Ligação do PN532: [nfc_pn532.md](../../docs/nfc_pn532.md).
