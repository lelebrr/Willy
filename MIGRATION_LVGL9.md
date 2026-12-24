# Migração LVGL 8.3.11 → 9.2 (Willy)

Data: 2026-12-21. Feita **sem compilar/gravar** (você não podia testar no momento).
Seu git é a rede de segurança — reverta com `git checkout -- <arquivo>` se precisar.

## Arquivos alterados
- `platformio.ini` — `lvgl/lvgl@8.3.11` → `^9.2.2`; removida a flag `-DLV_TICK_CUSTOM=1` (não existe no v9).
- `include/lv_conf.h` — reescrito para v9 (só overrides; o resto usa os defaults de `lv_conf_internal.h`).
- `src/core/display.cpp` — driver de display e de toque reescritos para a API v9.
- `src/ui/cyber_menu.cpp`, `src/ui/willy_splash.cpp` — renames de API (anim, botões, timers, transform).
- `src/core/main_menu.cpp`, `src/main.cpp` — `lv_scr_*` → `lv_screen_*`.

## Principais mudanças de API aplicadas
| v8 | v9 |
|---|---|
| `lv_disp_drv_t` / `lv_disp_draw_buf_t` + register | `lv_display_create` + `lv_display_set_flush_cb` + `lv_display_set_buffers` |
| `lv_indev_drv_t` + register | `lv_indev_create` + `lv_indev_set_type/read_cb` |
| flush `(disp_drv*, area, lv_color_t*)` + `color_p->full` | flush `(lv_display_t*, area, uint8_t* px_map)` |
| `LV_COLOR_16_SWAP 1` (config) | `lv_draw_sw_rgb565_swap()` dentro do flush |
| `lv_disp_flush_ready` | `lv_display_flush_ready` |
| `LV_INDEV_STATE_PR/REL` | `LV_INDEV_STATE_PRESSED/RELEASED` |
| `LV_TICK_CUSTOM` (config) | `lv_tick_set_cb(millis)` em `initLVGL()` |
| `lv_btn_create` | `lv_button_create` |
| `lv_anim_set_time/playback_time` | `lv_anim_set_duration/playback_duration` |
| `transform_zoom` / `transform_angle` | `transform_scale` / `transform_rotation` |
| `lv_mem_alloc/free` | `lv_malloc/free` |
| `timer->user_data` | `lv_timer_get_user_data(timer)` |
| `lv_tileview_get_tile_act` | `lv_tileview_get_tile_active` |
| `lv_timer_del` | `lv_timer_delete` |
| `LV_VER_RES` | `lv_display_get_vertical_resolution(NULL)` |
| `lv_scr_act` / `lv_scr_load_anim` / `FADE_ON` | `lv_screen_active` / `lv_screen_load_anim` / `FADE_IN` |

## Checklist ao compilar (NECESSÁRIO — nada disto foi verificado)
1. `pio run` limpo (`.pio` apagado). Se o LVGL não achar o `lv_conf.h`, confirme que
   `include/` continua no include path (está) — o v9 o acha igual ao v8.
2. **Cores da tela** no splash/cyber menu: se ficarem invertidas/trocadas, o byte-swap
   está ao contrário → remova a linha `lv_draw_sw_rgb565_swap(px_map, w*h);` em
   `display.cpp:my_disp_flush` (o painel já faz o swap por hardware).
3. **RAM**: `LV_MEM_SIZE` ficou em 48 KB (pool interno do v9). Se faltar memória de UI,
   suba para 64 KB em `lv_conf.h`. Os buffers grandes de draw continuam em PSRAM.
4. Toque, animações do splash (orca/partículas) e o Cyber Menu (tiles + setas) funcionando.

## O que NÃO foi feito (precisa de build/placa — proposta)
Você pediu "tudo atualizado e compatível com todo hardware". Com o firmware não-compilável
aqui, bumpar dependências ou fabricar board defs às cegas quebraria o build sem você poder
ver. Plano, em ordem de risco:

**A. Dependências** — hoje já estão recentes (NimBLE 2.3.7, RadioLib 7.4, ArduinoJson 7.4.3,
FastLED 3.10.3, plataforma pioarduino 55.03.39 / IDF 5.5). Recomendo:
   - Fixar os deps que hoje apontam para `.../heads/master.zip` (rc-switch, IRremoteESP8266,
     SmartRC-CC1101, MFRC522v2, XPowersLib, AnimatedGIF) num commit/tag — "master" muda
     sozinho e quebra builds reprodutíveis. Isto é o oposto de "atualizar", mas é o que torna
     o projeto estável; atualize-os de forma controlada, um a um, com build entre cada.
   - Rodar `pio pkg outdated` com a placa conectada e subir um dep por vez.

**B. Multi-board de verdade** — hoje há 2 placas (ESP32-S3-WROOM-1 N8R2 e N16R8), ambas
   com o mesmo env. Para "todo hardware":
   - Criar um env por placa em `platformio.ini` (ou `.ini` por board em `boards/<board>/`),
     movendo os `-D...PIN` e flags de TFT/rádios para o board, não para o env global.
   - Hoje quase tudo (pinos de TFT, CC1101, NRF24, GPS, touch) está hard-coded no env
     `willy_release`. Isso é o que impede compilar para outra placa sem editar à mão.
   - Candidatas óbvias de um fork estilo Bruce: S3-DevKitC genérico, M5Stack (Core/CardPuter),
     T-Embed/T-Deck (LilyGO), CYD (já há `lib/CYD-touch`). Cada uma precisa de build+flash
     para validar pinagem.

Ordem sugerida: **1)** validar este LVGL 9 na sua placa → **2)** extrair pinos do env para
os boards → **3)** fixar deps → **4)** adicionar placas uma a uma.
