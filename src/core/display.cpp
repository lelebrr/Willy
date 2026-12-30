#include "display.h"
#include "core/wifi/webInterface.h" // for server
#include "core/wifi/wg.h" //for isConnectedWireguard to print wireguard lock
#include "utils.h"
#include <Arduino.h>
#include <FreeRTOS.h>
#include <JPEGDecoder.h>
#include <interface.h> //for charging ischarging to print charging indicator
#include <lvgl.h>
#include <semphr.h>
#include <task.h>

#define MAX_MENU_SIZE (int)(tftHeight / 25)

// Send the ST7789 into or out of sleep mode
void panelSleep(bool on) {
#if defined(ST7789_2_DRIVER) || defined(ST7789_DRIVER)
  if (on) {
    tft.writecommand(0x10); // SLPIN: panel off
    vTaskDelay(pdMS_TO_TICKS(5));
  } else {
    tft.writecommand(0x11); // SLPOUT: panel on
    vTaskDelay(pdMS_TO_TICKS(120));
  }
#endif
  // Disables tft writings on the display
  tft.setSleepMode(on);
}

// isCharging() is provided by the board-specific interface.cpp

/* LVGL related static variables (v9) */
static lv_display_t *lvDisplay = NULL;
static lv_indev_t *lvTouch = NULL;
static lv_color_t *buf1 = NULL;
static lv_color_t *buf2 = NULL;

/* LVGL Thread Safety Mutex */
SemaphoreHandle_t lvgl_mutex = NULL;

/* Display flushing otimizado para ESP32-S3 (assinatura v9) */
void my_disp_flush(lv_display_t *disp, const lv_area_t *area,
                   uint8_t *px_map) {
  uint32_t w = (area->x2 - area->x1 + 1);
  uint32_t h = (area->y2 - area->y1 + 1);

  if (spiMutex && xSemaphoreTake(spiMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    // v9 removeu LV_COLOR_16_SWAP: o swap RGB565 é feito aqui.
    lv_draw_sw_rgb565_swap(px_map, w * h);

    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.pushColors((uint16_t *)px_map, w * h);
    tft.endWrite();
    xSemaphoreGive(spiMutex);
  }

  lv_display_flush_ready(disp);
}

/* Read the touchpad */
void updateTouchPoint() {
#ifdef HAS_TOUCH
  uint16_t tx, ty;
  bool touched = false;

  // Guard SPI bus access with mutex — tft.getTouch() internally uses
  // SPI.beginTransaction/endTransaction, which conflicts with LVGL's
  // my_disp_flush() running on the same SPI bus from another context.
  // Increased timeout from 50ms to 100ms for better reliability under load
  if (spiMutex && xSemaphoreTake(spiMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    touched = tft.getTouch(&tx, &ty);
    xSemaphoreGive(spiMutex);
  } else if (spiMutex) {
    // Debug: log occasional mutex failures (not every frame to avoid spam)
    static uint32_t lastFail = 0;
    if (millis() - lastFail > 5000) {
      usbSerial.println(
          "[TOUCH] WARNING: Failed to acquire SPI mutex (timeout)");
      lastFail = millis();
    }
  }

  if (touched) {
    // Correção de coordenadas invertidas (como no clean_demo)
    touchPoint.x = tftWidth - tx;
    touchPoint.y = tftHeight - ty;
    touchPoint.pressed = true;
    static uint32_t lastTouchLog = 0;
    if (millis() - lastTouchLog > 500) {
      usbSerial.printf("[TOUCH] raw x=%d y=%d, corrected x=%d y=%d\n", tx, ty,
                       touchPoint.x, touchPoint.y);
      lastTouchLog = millis();
    }
    touchHeatMap(touchPoint);
    if (wakeUpScreen()) {
      AnyKeyPress = true;
    }
  } else {
    touchPoint.pressed = false;
  }
#endif
}

void my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data) {
  if (touchPoint.pressed) {
    data->state = LV_INDEV_STATE_PRESSED;
    data->point.x = touchPoint.x;
    data->point.y = touchPoint.y;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

void initLVGL() {
  usbSerial.println("[LVGL] Starting lv_init()...");
  lv_init();

  // v9: fonte de tick em tempo de execução (substitui LV_TICK_CUSTOM)
  lv_tick_set_cb((lv_tick_get_cb_t)millis);

  // Create the LVGL mutex for thread safety
  lvgl_mutex = xSemaphoreCreateMutex();

  usbSerial.println("[LVGL] lv_init() done.");

  // Buffer de 20 linhas. v9: set_buffers espera o tamanho em BYTES.
  size_t buffer_px = tftWidth * 20;
  size_t buffer_bytes = buffer_px * sizeof(lv_color_t);
  usbSerial.printf("[LVGL] Buffer size: %u bytes\n", (unsigned)buffer_bytes);

  if (psramFound()) {
    usbSerial.println("[LVGL] PSRAM found, allocating...");
    buf1 = (lv_color_t *)ps_malloc(buffer_bytes);
    buf2 = (lv_color_t *)ps_malloc(buffer_bytes);
    usbSerial.printf("[LVGL] PSRAM buffers: buf1=%p, buf2=%p\n", buf1, buf2);
  }

  if (!buf1) {
    usbSerial.println("[LVGL] Allocating buf1 in internal RAM...");
    buf1 = (lv_color_t *)malloc(buffer_bytes);
  }
  if (!buf2) {
    usbSerial.println("[LVGL] Allocating buf2 in internal RAM...");
    buf2 = (lv_color_t *)malloc(buffer_bytes);
  }
  usbSerial.printf("[LVGL] Final buffers: buf1=%p, buf2=%p\n", buf1, buf2);

  /* v9: cria display, define flush e buffers (modo parcial) */
  lvDisplay = lv_display_create(tftWidth, tftHeight);
  lv_display_set_flush_cb(lvDisplay, my_disp_flush);
  lv_display_set_buffers(lvDisplay, buf1, buf2, buffer_bytes,
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  usbSerial.println("[LVGL] display registered.");

  /* v9: cria o input device de toque */
  lvTouch = lv_indev_create();
  lv_indev_set_type(lvTouch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(lvTouch, my_touchpad_read);
  usbSerial.println("[LVGL] input device registered.");
}

//================================================================================
// FUNÇÕES DE DISPLAY AUSENTES - IMPLEMENTAÇÕES
//================================================================================

// Funções padprintln - imprime com padding
void padprintln(const String &s, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(s);
}

void padprintln(const char str[], int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(str);
}

void padprintln(char c, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(c);
}

void padprintln(unsigned char b, int base, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(b, base);
}

void padprintln(int n, int base, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(n, base);
}

void padprintln(unsigned int n, int base, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(n, base);
}

void padprintln(long n, int base, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(n, base);
}

void padprintln(unsigned long n, int base, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(n, base);
}

void padprintln(long long n, int base, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println((long)n, base); // TFT_eSPI não suporta long long diretamente
}

void padprintln(unsigned long long n, int base, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println((unsigned long)n,
              base); // TFT_eSPI não suporta unsigned long long diretamente
}

void padprintln(double n, int digits, int16_t padx) {
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.println(n, digits);
}

// Funções padprintf - printf com padding
void padprintf(int16_t padx, const char *format, ...) {
  va_list args;
  va_start(args, format);
  char buffer[256];
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  tft.setCursor(BORDER_PAD_X + padx, tft.getCursorY());
  tft.print(buffer);
}

void padprintf(const char *format, ...) {
  va_list args;
  va_start(args, format);
  char buffer[256];
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  tft.setCursor(BORDER_PAD_X, tft.getCursorY());
  tft.print(buffer);
}

// Funções padprint - imprime sem quebra de linha
void padprint(const String &s, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(s);
}

void padprint(const char str[], int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(str);
}

void padprint(char c, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(c);
}

void padprint(unsigned char b, int base, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(b, base);
}

void padprint(int n, int base, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(n, base);
}

void padprint(unsigned int n, int base, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(n, base);
}

void padprint(long n, int base, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(n, base);
}

void padprint(unsigned long n, int base, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(n, base);
}

void padprint(long long n, int base, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print((long)n, base); // TFT_eSPI não suporta long long diretamente
}

void padprint(unsigned long long n, int base, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print((unsigned long)n,
            base); // TFT_eSPI não suporta unsigned long long diretamente
}

void padprint(double n, int digits, int16_t padx) {
  tft.setCursor(padx * BORDER_PAD_X, tft.getCursorY());
  tft.print(n, digits);
}

//================================================================================
// OUTRAS FUNÇÕES DE DISPLAY AUSENTES
//================================================================================

// Função printSubtitle
void printSubtitle(String subtitle, bool withLine) {
  tft.setCursor(BORDER_PAD_X, BORDER_PAD_Y + STATUS_BAR_HEIGHT + 10);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);

  // Quebra de linha automática para texto longo
  int maxCharsPerLine = (tftWidth - 2 * BORDER_PAD_X) /
                        6; // Aproximadamente 6 pixels por caractere
  if ((int)subtitle.length() > maxCharsPerLine) {
    String remaining = subtitle;
    int yOffset = 0;
    while (remaining.length() > 0) {
      String line;
      if ((int)remaining.length() <= maxCharsPerLine) {
        line = remaining;
        remaining = "";
      } else {
        int spaceIndex = remaining.lastIndexOf(' ', maxCharsPerLine);
        if (spaceIndex > 0) {
          line = remaining.substring(0, spaceIndex);
          remaining = remaining.substring(spaceIndex + 1);
        } else {
          line = remaining.substring(0, maxCharsPerLine);
          remaining = remaining.substring(maxCharsPerLine);
        }
      }
      tft.setCursor(BORDER_PAD_X,
                    BORDER_PAD_Y + STATUS_BAR_HEIGHT + 10 + yOffset);
      tft.println(line);
      yOffset += 10; // Altura aproximada da linha
    }
  } else {
    tft.println(subtitle);
  }

  if (withLine) {
    tft.drawLine(BORDER_OFFSET_FROM_SCREEN_EDGE,
                 BORDER_PAD_Y + STATUS_BAR_HEIGHT + 25,
                 tftWidth - BORDER_OFFSET_FROM_SCREEN_EDGE,
                 BORDER_PAD_Y + STATUS_BAR_HEIGHT + 25, willyConfig.priColor);
  }
}

// Função printCenterFootnote
void printCenterFootnote(String text) {
  int centerX = (tftWidth - (text.length() * 6)) / 2;
  tft.setCursor(centerX, tftHeight - 40);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
  tft.println(text);
}

// Função printFootnote
void printFootnote(String text) {
  tft.setCursor(BORDER_PAD_X, tftHeight - 40);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
  tft.println(text);
}

// Função getColorVariation
uint16_t getColorVariation(uint16_t color, int delta, int direction) {
  uint8_t r = (color >> 11) & 0x1F;
  uint8_t g = (color >> 5) & 0x3F;
  uint8_t b = color & 0x1F;

  if (direction == 0) { // variar todos
    r = constrain(r + delta, 0, 31);
    g = constrain(g + delta, 0, 63);
    b = constrain(b + delta, 0, 31);
  } else if (direction == 1) { // variar apenas vermelho
    r = constrain(r + delta, 0, 31);
  } else if (direction == 2) { // variar apenas verde
    g = constrain(g + delta, 0, 63);
  } else if (direction == 3) { // variar apenas azul
    b = constrain(b + delta, 0, 31);
  }

  return (r << 11) | (g << 5) | b;
}

// Função progressHandler
void progressHandler(int progress, size_t total, String message) {
  static int lastProgress = -1;
  if (progress != lastProgress) {
    tft.setCursor(BORDER_PAD_X, tftHeight - 60);
    tft.printf("Progress: %d/%d - %s", progress, (int)total, message.c_str());
    lastProgress = progress;
  }
}

// Função resetTftDisplay
void resetTftDisplay(int x, int y, uint16_t fc, int size, uint16_t bg,
                     uint16_t screen) {
  tft.fillScreen(screen);
  tft.setCursor(x, y);
  tft.setTextColor(fc, bg);
  tft.setTextSize(size);
}

// Funções de display de mensagens
void displayError(String txt, bool waitKeyPress) {
  tft.fillRect(0, tftHeight - 60, tftWidth, 60, TFT_RED);
  tft.setCursor(10, tftHeight - 50);
  tft.setTextColor(TFT_WHITE, TFT_RED);
  tft.println("ERROR: " + txt);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);

  if (waitKeyPress) {
    while (!check(AnyKeyPress))
      vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

void displaySuccess(String txt, bool waitKeyPress) {
  tft.fillRect(0, tftHeight - 60, tftWidth, 60, TFT_GREEN);
  tft.setCursor(10, tftHeight - 50);
  tft.setTextColor(TFT_WHITE, TFT_GREEN);
  tft.println("SUCCESS: " + txt);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);

  if (waitKeyPress) {
    while (!check(AnyKeyPress))
      vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

void displayWarning(String txt, bool waitKeyPress) {
  tft.fillRect(0, tftHeight - 60, tftWidth, 60, TFT_YELLOW);
  tft.setCursor(10, tftHeight - 50);
  tft.setTextColor(TFT_BLACK, TFT_YELLOW);
  tft.println("WARNING: " + txt);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);

  if (waitKeyPress) {
    while (!check(AnyKeyPress))
      vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

void displayInfo(String txt, bool waitKeyPress) {
  tft.fillRect(0, tftHeight - 60, tftWidth, 60, TFT_BLUE);
  tft.setCursor(10, tftHeight - 50);
  tft.setTextColor(TFT_WHITE, TFT_BLUE);
  tft.println("INFO: " + txt);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);

  if (waitKeyPress) {
    while (!check(AnyKeyPress))
      vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

void displayRedStripe(String text, uint16_t fgcolor, uint16_t bgcolor) {
  tft.fillRect(0, tftHeight - 60, tftWidth, 60, bgcolor);
  tft.setCursor(10, tftHeight - 50);
  tft.setTextColor(fgcolor, bgcolor);
  tft.println(text);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
}

void displayTextLine(String txt, bool waitKeyPress) {
  tft.fillRect(0, tftHeight - 60, tftWidth, 60, willyConfig.priColor);
  tft.setCursor(10, tftHeight - 50);
  tft.setTextColor(willyConfig.bgColor, willyConfig.priColor);
  tft.println(txt);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);

  if (waitKeyPress) {
    while (!check(AnyKeyPress))
      vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

// Navegação dos menus (loopOptions, drawOptions, drawSubmenu)
int loopOptions(
    std::vector<Option> &options, uint8_t menuType, const char *subText, int index, bool interpreter
) {
    if (options.empty()) return -1;
    if (!subText) subText = "";
    Opt_Coord coord;
    bool redraw = true;
    bool exit = false;
    int menuSize = options.size();
    int devModeCounter = 0;
    static unsigned long _clock_bat_timer = millis();
    if (options.size() > MAX_MENU_SIZE) { menuSize = MAX_MENU_SIZE; }
    if (index > 0)
        tft.fillRoundRect(
            tftWidth * 0.10,
            tftHeight / 2 - menuSize * (FM * 8 + 4) / 2 - 5,
            tftWidth * 0.8,
            (FM * 8 + 4) * menuSize + 10,
            5,
            willyConfig.bgColor
        );
    if (index < 0 || index >= (int)options.size()) index = 0;
    bool firstRender = true;
    drawMainBorder();
    while (1) {
        // Check for shutdown before drawing menu to avoid drawing a black bar on the screen
        if (exit) break;
        if (menuType == MENU_TYPE_MAIN) {
            checkReboot();
            if (devModeCounter >= 5 && !willyConfig.devMode) {
                willyConfig.setDevMode(true);
                displayInfo("Modo Dev Ativado", true);
            }
            if (millis() - _clock_bat_timer > 30000) {
                _clock_bat_timer = millis();
                drawStatusBar(); // update clock and battery status each 30s
            }
        }

        if (redraw) {
            menuOptionType = menuType; // updates menutype to the remote controller
            menuOptionLabel = subText;
            // update the hovered
            for (auto &opt : options) opt.hovered = false;
            options[index].hovered = true;

            bool renderedByLambda = false;
            if (options[index].hover)
                renderedByLambda = options[index].hover(options[index].hoverPointer, true);

            if (!renderedByLambda) {
                if (menuType == MENU_TYPE_SUBMENU) drawSubmenu(index, options, subText);
                else
                    coord = drawOptions(
                        index,
                        options,
                        willyConfig.priColor,
                        willyConfig.secColor,
                        willyConfig.bgColor,
                        firstRender
                    );
            }
            firstRender = false;
            redraw = false;
        }

        // handleSerialCommands(); // always use serial task for it
#ifdef HAS_KEYBOARD
        checkShortcutPress(); // shortctus to quickly start apps without navigating the menus
#endif

        if (menuType == MENU_TYPE_REGULAR) {
            String txt = options[index].label;
            displayScrollingText(txt, coord);
        }

        // Checks ESC Press first, to not exit after PrevPress is processed
        // PrevPress condition is a StickCPlus workaround, as it uses the same button for Prev and Esc
        // Same happens to Core and some other boards
        if (EscPress && PrevPress) EscPress = false;
        if (menuType != MENU_TYPE_MAIN && check(EscPress)) {
            index = -1;
            break;
        }

        if (PrevPress || check(UpPress)) {
            devModeCounter = 0;
#ifdef HAS_KEYBOARD
            check(PrevPress);
            if (index == 0) index = options.size() - 1;
            else if (index > 0) index--;
            redraw = true;
#else
            long _tmp = millis();
            // InputHandler() only sets the flags, so consume PrevPress to notice the release
            bool held = check(PrevPress) && menuType != MENU_TYPE_MAIN;
            LongPress = true;
            while (held && millis() - _tmp <= 700) {
                vTaskDelay(40 / portTICK_PERIOD_MS);
                held = check(PrevPress);
            }
            LongPress = false;
            if (held) { // longpress detected to exit
                index = -1;
                break;
            } else {
                if (index == 0) index = options.size() - 1;
                else if (index > 0) index--;
                redraw = true;
            }
#endif
        }
        /* DW Btn to next item */
        if (check(NextPress) || check(DownPress)) {
            index++;
            if ((index + 1) > options.size()) {
                if (!willyConfig.devMode) devModeCounter++;
                index = 0;
            }
            redraw = true;
        }
        // a held joystick sets the flags every 20 ms: limit the scroll speed
        vTaskDelay((redraw ? 150 : 10) / portTICK_PERIOD_MS);
        if (redraw) NextPress = PrevPress = UpPress = DownPress = false;

        /* Select and run function
        forceMenuOption is set by a SerialCommand to force a selection within the menu
        */
        if (check(SelPress) || forceMenuOption >= 0) {
            uint16_t chosen = index;
            if (forceMenuOption >= 0) {
                chosen = forceMenuOption;
                forceMenuOption = -1; // reset SerialCommand navigation option
                Serial.print("Forcely ");
            }
            if (chosen >= options.size()) continue; // comes from serial/WebUI
            Serial.println("Selected: " + String(options[chosen].label));
            // copy: submenus reassign the global options vector while this runs
            auto operation = options[chosen].operation;
            if (operation) operation();
            break;
        }
        // interpreter_start -> running the interpreter
        // interpreter -> loopOptions helper inside the Javascript
        if (interpreter_state > 0 && !interpreter) { break; }
    }
    return index;
}

// Items without a real function are shown in brown
static uint16_t labelColor(const Option &option, uint16_t color) {
    return option.label.startsWith(FAKE_PREFIX) ? TFT_BROWN : color;
}

Option fakeOption(const char *name) {
    return Option(String(FAKE_PREFIX) + name, []() { displayWarning("Falso: sem funcao real", true); });
}

Opt_Coord drawOptions(
    int index, std::vector<Option> &options, uint16_t fgcolor, uint16_t selcolor, uint16_t bgcolor,
    bool firstRender
) {
    Opt_Coord coord;
    int menuSize = options.size();
    if (options.size() > MAX_MENU_SIZE) { menuSize = MAX_MENU_SIZE; }

    // Uncomment to update the statusBar (causes flickering)
    // drawStatusBar();

    int32_t optionsTopY = tftHeight / 2 - menuSize * (FM * 8 + 4) / 2 - 5;
    tft.drawPixel(0, 0, willyConfig.bgColor);
    if (firstRender) {
        tft.fillRoundRect(
            tftWidth * 0.10, optionsTopY, tftWidth * 0.8, (FM * 8 + 4) * menuSize + 10, 5, bgcolor
        );
        tft.drawRoundRect(
            tftWidth * 0.10,
            tftHeight / 2 - menuSize * (FM * 8 + 4) / 2 - 5,
            tftWidth * 0.8,
            (FM * 8 + 4) * menuSize + 10,
            5,
            fgcolor
        );
    }

    tft.setTextColor(fgcolor, bgcolor);
    tft.setTextSize(FM);
    tft.setCursor(tftWidth * 0.10 + 5, tftHeight / 2 - menuSize * (FM * 8 + 4) / 2);

    int i = 0;
    int init = 0;
    int cont = 1;
    menuSize = options.size();
    if (index >= MAX_MENU_SIZE) init = index - MAX_MENU_SIZE + 1;
    for (i = 0; i < menuSize; i++) {
        if (i >= init) {
            if (options[i].selected) tft.setTextColor(selcolor, bgcolor); // if selected, change Text color
            else tft.setTextColor(labelColor(options[i], fgcolor), bgcolor);

            String text = "";
            if (i == index) {
                text += ">";
                coord.x = tftWidth * 0.10 + 5 + FM * LW;
                coord.y = tft.getCursorY() + 4;
                coord.size = (tftWidth * 0.8 - 10) / (LW * FM) - 1;
                coord.fgcolor = labelColor(options[i], fgcolor);
                coord.bgcolor = bgcolor;
            } else text += " ";
            text += String(options[i].label) + "              ";
            tft.setCursor(tftWidth * 0.10 + 5, tft.getCursorY() + 4);
            tft.println(text.substring(0, (tftWidth * 0.8 - 10) / (LW * FM) - 1));
            cont++;
        }
        if (cont > MAX_MENU_SIZE) goto Exit;
    }
Exit:
    if (options.size() > MAX_MENU_SIZE) menuSize = MAX_MENU_SIZE;
#if defined(HAS_TOUCH)
    TouchFooter();
#endif
    return coord;
}

void drawSubmenu(int index, std::vector<Option> &options, const char *title) {
    drawStatusBar();
    int menuSize = options.size();
    tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
    tft.setTextSize(FP);
    tft.drawPixel(0, 0, 0);
    tft.fillRect(6, 30, tftWidth - 12, 8 * FP, willyConfig.bgColor);
    tft.drawString(title, 12, 30);

    // middle of the drawing area
    int middle = 25 /*status*/ + (tftHeight - 30 /*status + bottom margin*/) / 2;
    // drawCentreString uses TC_DATUM, so we need to adjust the Y position
    // 42 ensures that title isnt touched( 30 + 8 (LH) + 4(Margin))
    int middle_up = middle - (tftHeight - 42) / 3 - FM * LH / 2 + 4;
    int middle_down = middle + (tftHeight - 42) / 3 - FM * LH / 2;

    tft.setTextSize(FM);
#if defined(HAS_TOUCH)
    tft.drawCentreString("/\\", tftWidth / 2, middle_up - (FM * LH + 6), 1);
#endif
    // Previous item
    const Option &previous = options[index - 1 >= 0 ? index - 1 : menuSize - 1];
    tft.setTextColor(labelColor(previous, willyConfig.secColor));
    tft.fillRect(6, middle_up, tftWidth - 12, 8 * FM, willyConfig.bgColor);
    tft.drawCentreString(previous.label, tftWidth / 2, middle_up, SMOOTH_FONT);

    // Selected item
    int selectedTextSize = options[index].label.length() <= tftWidth / (LW * FG) - 1 ? FG : FM;
    tft.setTextSize(selectedTextSize);
    tft.setTextColor(labelColor(options[index], willyConfig.priColor));
    tft.fillRect(6, middle - FG * LH / 2 - 1, tftWidth - 12, FG * LH + 5, willyConfig.bgColor);
    tft.drawCentreString(options[index].label, tftWidth / 2, middle - selectedTextSize * LH / 2, SMOOTH_FONT);
    tft.drawFastHLine(
        tftWidth / 2 - strlen(options[index].label.c_str()) * selectedTextSize * LW / 2,
        middle + selectedTextSize * LH / 2 + 1,
        strlen(options[index].label.c_str()) * selectedTextSize * LW,
        willyConfig.priColor
    );
    // Next Item
    const Option &next = options[index + 1 < menuSize ? index + 1 : 0];
    tft.setTextSize(FM);
    tft.setTextColor(labelColor(next, willyConfig.secColor));
    tft.fillRect(6, middle_down, tftWidth - 12, 8 * FM, willyConfig.bgColor);
    tft.drawCentreString(next.label, tftWidth / 2, middle_down, SMOOTH_FONT);

    tft.fillRect(tftWidth - 5, 0, 5, tftHeight, willyConfig.bgColor);
    tft.fillRect(tftWidth - 5, index * tftHeight / menuSize, 5, tftHeight / menuSize, willyConfig.priColor);

#if defined(HAS_TOUCH)
    tft.drawCentreString("\\/", tftWidth / 2, middle_down + (FM * LH + 6), 1);
    tft.setTextColor(getColorVariation(willyConfig.priColor), willyConfig.bgColor);
    tft.drawString("[ x ]", 7, 7, 1);
    TouchFooter();
#endif
}

// Funções de borda
void drawMainBorder(bool clear) {
  if (clear) {
    tft.fillScreen(willyConfig.bgColor);
  }

  tft.drawRect(BORDER_OFFSET_FROM_SCREEN_EDGE, BORDER_OFFSET_FROM_SCREEN_EDGE,
               tftWidth - (2 * BORDER_OFFSET_FROM_SCREEN_EDGE),
               tftHeight - (2 * BORDER_OFFSET_FROM_SCREEN_EDGE),
               willyConfig.priColor);

  tft.setCursor(BORDER_PAD_X, BORDER_PAD_Y);
}

void drawMainBorderWithTitle(String title, bool clear) {
  drawMainBorder(clear);

  // Desenha título na parte superior da borda
  int titleX = (tftWidth - (title.length() * 6)) /
               2; // 6 pixels por caractere aproximado
  tft.setCursor(titleX, BORDER_OFFSET_FROM_SCREEN_EDGE + 5);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
  tft.print(title);

  // Linha horizontal abaixo do título
  tft.drawLine(BORDER_OFFSET_FROM_SCREEN_EDGE,
               BORDER_OFFSET_FROM_SCREEN_EDGE + STATUS_BAR_HEIGHT,
               tftWidth - BORDER_OFFSET_FROM_SCREEN_EDGE,
               BORDER_OFFSET_FROM_SCREEN_EDGE + STATUS_BAR_HEIGHT,
               willyConfig.priColor);

  tft.setCursor(BORDER_PAD_X, BORDER_PAD_Y + STATUS_BAR_HEIGHT);
}

void printTitle(String title) {
  tft.setCursor(BORDER_PAD_X, BORDER_PAD_Y);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
  tft.println(title);
}

//================================================================================
// MAIS FUNÇÕES DE DISPLAY FALTANTES
//================================================================================

// Função wakeUpScreen
bool wakeUpScreen() {
  // Implementação básica - sempre retorna true
  return true;
}

// Função drawStatusBar
void drawStatusBar() {
  // Desenha uma barra de status simples na parte superior
  tft.fillRect(0, 0, tftWidth, STATUS_BAR_HEIGHT, willyConfig.priColor);
  tft.setCursor(5, 5);
  tft.setTextColor(willyConfig.bgColor, willyConfig.priColor);
  tft.print("WILLY ESP32-S3");
}

// Funções de ícones pequenos
void drawWifiSmall(int x, int y) {
  // Desenha um ícone WiFi simples
  tft.drawCircle(x + 5, y + 2, 2, willyConfig.priColor);
  tft.drawCircle(x + 5, y + 5, 4, willyConfig.priColor);
  tft.drawCircle(x + 5, y + 8, 6, willyConfig.priColor);
}

void drawWebUISmall(int x, int y) {
  // Desenha um ícone de web simples
  tft.drawCircle(x + 5, y + 5, 4, willyConfig.priColor);
  tft.drawLine(x + 1, y + 5, x + 9, y + 5, willyConfig.priColor);
  tft.drawLine(x + 5, y + 1, x + 5, y + 9, willyConfig.priColor);
}

void drawBLESmall(int x, int y) {
  // Desenha um ícone BLE simples
  tft.drawCircle(x + 3, y + 3, 2, willyConfig.priColor);
  tft.drawCircle(x + 7, y + 7, 2, willyConfig.priColor);
  tft.drawLine(x + 3, y + 3, x + 7, y + 7, willyConfig.priColor);
}

void drawBLE_beacon(int x, int y, uint16_t color) {
  // Desenha um beacon BLE
  tft.drawCircle(x + 5, y + 5, 4, color);
  tft.fillCircle(x + 5, y + 5, 2, color);
}

void drawGPS(int x, int y) {
  // Desenha um ícone GPS
  tft.drawTriangle(x + 2, y + 8, x + 5, y + 2, x + 8, y + 8,
                   willyConfig.priColor);
  tft.drawCircle(x + 5, y + 5, 2, willyConfig.priColor);
}

void drawGpsSmall(int x, int y) {
  // Desenha um ícone GPS pequeno
  tft.drawTriangle(x + 1, y + 4, x + 3, y + 1, x + 5, y + 4,
                   willyConfig.priColor);
  tft.drawPixel(x + 3, y + 3, willyConfig.priColor);
}

void drawCreditCard(int x, int y) {
  // Desenha um ícone de cartão de crédito
  tft.drawRect(x, y, 10, 6, willyConfig.priColor);
  tft.drawLine(x + 2, y + 2, x + 8, y + 2, willyConfig.priColor);
  tft.drawLine(x + 2, y + 4, x + 8, y + 4, willyConfig.priColor);
}

void drawMfkey32Icon(int x, int y) {
  // Desenha ícone MFKEY32
  tft.drawRect(x, y, 8, 6, willyConfig.priColor);
  tft.setCursor(x + 10, y);
  tft.setTextSize(1);
  tft.print("32");
}

void drawMfkey64Icon(int x, int y) {
  // Desenha ícone MFKEY64
  tft.drawRect(x, y, 8, 6, willyConfig.priColor);
  tft.setCursor(x + 10, y);
  tft.setTextSize(1);
  tft.print("64");
}

// Funções de footer
void TouchFooter(uint16_t color) {
  tft.fillRect(0, tftHeight - 30, tftWidth, 30, color);
  tft.setCursor(10, tftHeight - 20);
  tft.setTextColor(willyConfig.bgColor, color);
  tft.print("Touch Screen Active");
}

void MegaFooter(uint16_t color) {
  tft.fillRect(0, tftHeight - 30, tftWidth, 30, color);
  tft.setCursor(10, tftHeight - 20);
  tft.setTextColor(willyConfig.bgColor, color);
  tft.print("Mega Mode Active");
}

// Função drawBatteryStatus
void drawBatteryStatus(uint8_t bat) {
  int x = tftWidth - 40;
  int y = 5;

  // Desenha contorno da bateria
  tft.drawRect(x, y, 30, 12, willyConfig.priColor);
  tft.fillRect(x + 30, y + 3, 3, 6, willyConfig.priColor);

  // Desenha nível da bateria
  int level = map(bat, 0, 100, 0, 26);
  uint16_t color = (bat > 20) ? TFT_GREEN : (bat > 10) ? TFT_YELLOW : TFT_RED;
  tft.fillRect(x + 2, y + 2, level, 8, color);

  // Mostra porcentagem
  tft.setCursor(x - 25, y + 2);
  tft.printf("%d%%", bat);
}

// Função drawWireguardStatus
void drawWireguardStatus(int x, int y) {
  tft.setCursor(x, y);
  tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
  tft.print("WG");
}

//================================================================================
// MAIS FUNÇÕES CRÍTICAS FALTANTES
//================================================================================

// Função getComplementaryColor2
uint16_t getComplementaryColor2(uint16_t color) {
  // Retorna uma cor complementar simples
  return (color ^ 0xFFFF) & 0xFFFF;
}

static void drawButton(
    int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, const char *text, bool inverted = false
) {
    if (inverted) {
        tft.fillRoundRect(x, y, w, h, 5, color);
    } else {
        tft.fillRoundRect(x, y, w, h, 5, TFT_BLACK);
        tft.drawRoundRect(x, y, w, h, 5, color);
    }
    tft.setTextColor(inverted ? TFT_BLACK : color);
    tft.drawString(text, x + w / 2, y + h);
}

// Returns the side of the chosen button: 0 = left, 1 = center, 2 = right. Esc picks the first one.
int8_t displayMessage(
    const char *message, const char *leftButton, const char *centerButton, const char *rightButton,
    uint16_t color
) {
#ifdef HAS_SCREEN
    uint8_t oldTextDatum = tft.getTextDatum();
#endif

    drawMainBorder(true);
    tft.setTextColor(color);
    tft.setTextSize(FM);
    tft.setTextDatum(TC_DATUM);

    // Handle newline characters in message
    String msg = String(message);
    int lines = 1;
    for (char c : msg) lines += c == '\n';
    int y = max(10, (tftHeight - 25 - lines * FM * 8) / 2);
    int start = 0;
    int end = msg.indexOf('\n');

    while (end != -1) {
        tft.drawString(msg.substring(start, end), tftWidth / 2, y);
        y += FM * 8;
        start = end + 1;
        end = msg.indexOf('\n', start);
    }
    tft.drawString(msg.substring(start), tftWidth / 2, y);

    tft.setTextDatum(BC_DATUM);
    int16_t buttonHeight = 20;
    int16_t buttonY = tftHeight - buttonHeight - 5;
    int16_t buttonWidth = tftWidth / 3 - 10;

    int8_t totalButtons = (leftButton ? 1 : 0) + (centerButton ? 1 : 0) + (rightButton ? 1 : 0);
    if (totalButtons == 0) totalButtons = 1; // message only: any selection closes it
    int8_t selected = 0; // Start at first available button
    bool redraw = true;
    SelPress = false; // the press that opened the dialog must not answer it

    while (true) {
        // Same workaround as loopOptions: some boards share the Prev and Esc button
        if (EscPress && PrevPress) EscPress = false;
        if (check(EscPress)) { // cancel: first button is always the safe one
            selected = 0;
            break;
        }
        if (check(PrevPress)) {
            selected = (selected - 1 + totalButtons) % totalButtons; // Cycle backward
            redraw = true;
        }
        if (check(NextPress)) {
            selected = (selected + 1) % totalButtons; // Cycle forward
            redraw = true;
        }
        if (check(SelPress)) { break; }

        // Draw buttons with selection highlighting
        int8_t index = 0;

        if (redraw) {
            if (leftButton) {
                drawButton(5, buttonY, buttonWidth, buttonHeight, color, leftButton, selected == index);
                index++;
            }

            if (centerButton) {
                drawButton(
                    tftWidth / 3 + 5,
                    buttonY,
                    buttonWidth,
                    buttonHeight,
                    color,
                    centerButton,
                    selected == index
                );
                index++;
            }

            if (rightButton) {
                drawButton(
                    tftWidth * 2 / 3 + 5,
                    buttonY,
                    buttonWidth,
                    buttonHeight,
                    color,
                    rightButton,
                    selected == index
                );
            }
            redraw = false;
        }

        delay(10);
    }

#ifdef HAS_SCREEN
    tft.setTextDatum(oldTextDatum);
#endif

    if (!leftButton) selected++;
    if (!centerButton && selected >= 1) selected = 2;
    return selected;
}

// Função turnOffDisplay
void turnOffDisplay() {
  // Implementação básica - apenas limpa a tela
  if (spiMutex && xSemaphoreTake(spiMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
    tft.fillScreen(TFT_BLACK);
    xSemaphoreGive(spiMutex);
  }
}

// Funções de arquivo e imagem (implementações básicas)
Opt_Coord listFiles(int index, std::vector<FileList> fileList) {
  Opt_Coord coord;
  coord.x = 10;
  coord.y = 30 + (index * 15);
  coord.size = 10;
  coord.fgcolor = willyConfig.priColor;
  coord.bgcolor = willyConfig.bgColor;
  return coord;
}

void displayScrollingText(const String &text, Opt_Coord &coord) {
    int len = text.length();
    String displayText = text + "        "; // Add spaces for smooth looping
    int scrollLen = len + 8;                // Full text plus space buffer
    static int i = 0;
    static long _lastmillis = 0;
    tft.setTextColor(coord.fgcolor, coord.bgcolor);
    if (len < coord.size) {
        // Text fits within limit, no scrolling needed
        return;
    } else if (millis() > _lastmillis + 200) {
        String scrollingPart =
            displayText.substring(i, i + (coord.size - 1)); // Display charLimit characters at a time
        tft.fillRect(
            coord.x,
            coord.y,
            (coord.size - 1) * LW * tft.getTextSize(),
            LH * tft.getTextSize(),
            willyConfig.bgColor
        ); // Clear display area
        tft.setCursor(coord.x, coord.y);
        tft.setCursor(coord.x, coord.y);
        tft.print(scrollingPart);
        if (i >= scrollLen - coord.size) i = -1; // Loop back
        _lastmillis = millis();
        i++;
        if (i == 1) _lastmillis = millis() + 1000;
    }
}

//================================================================================
// MAIS FUNÇÕES FALTANTES - CONTINUAÇÃO
//================================================================================

// Função setTftDisplay
void setTftDisplay(int x, int y, uint16_t fc, int size, uint16_t bg) {
  tft.setCursor(x, y);
  tft.setTextColor(fc, bg);
  tft.setTextSize(size);
}

// Função isCharging (se existir)
bool __attribute__((weak)) isCharging() {
  // Implementação básica - retorna false
  return false;
}
